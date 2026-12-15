#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Importe un livre audio vers le format OpenLunii (carte SD).

Entrées acceptées :
  - un fichier unique (M4B, M4A, MP3...) avec ou sans chapitres intégrés ;
  - un répertoire de fichiers audio (un fichier = un chapitre, ordre naturel).

Sortie : <sd>/audiobooks/<id>/{metadata.json, cover.bmp, 001.mp3, ...}

Choix d'encodage (docs/decisions/0004-decodeur-mp3.md) :
  MP3 mono, débit CONSTANT (CBR), sans trame Xing/Info ni ID3, pour un
  décodage léger et un positionnement temporel exact par calcul d'offset.
Couverture : BMP 320x240 RGB565 (directement exploitable par un écran SPI
16 bits, sans décodeur JPEG/PNG sur le microcontrôleur).

Dépendances : Python >= 3.9, ffmpeg et ffprobe dans le PATH. Aucune
bibliothèque Python tierce.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
from dataclasses import dataclass, field
from pathlib import Path

FORMAT = "openlunii-book"
VERSION = 1
ID_MAX = 32
AUDIO_EXT = {".mp3", ".m4a", ".m4b", ".aac", ".ogg", ".opus", ".flac", ".wav"}
TITLE_MAX = 63          # alignés sur les limites du firmware (octets UTF-8, hors '\0')
CHAPTER_TITLE_MAX = 47
AUTHOR_MAX = 47
SCREEN_W, SCREEN_H = 320, 240


# --- Fonctions pures (testées) ------------------------------------------

def slugify(text: str) -> str:
    norm = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()
    return re.sub(r"[^a-z0-9]+", "-", norm.lower()).strip("-")


def make_book_id(title: str, author: str, durations_ms: list[int]) -> str:
    """Identifiant stable : même livre (titre, auteur, découpage) -> même id,
    donc progression conservée lors d'une ré-importation."""
    digest = hashlib.sha1(
        json.dumps([title, author, durations_ms], ensure_ascii=False).encode()).hexdigest()[:8]
    base = slugify(title)[: ID_MAX - 9].strip("-") or "livre"
    return f"{base}-{digest}"


def valid_book_id(book_id: str) -> bool:
    return 0 < len(book_id) <= ID_MAX and re.fullmatch(r"[a-z0-9_-]+", book_id) is not None


def truncate_utf8(text: str, max_bytes: int) -> str:
    """Tronque sans couper un caractère (le firmware tronque aussi, mais on
    préfère maîtriser le résultat)."""
    out = text.strip()
    while len(out.encode()) > max_bytes:
        out = out[:-1]
    return out


def natural_key(name: str):
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", name)]


@dataclass
class ChapterPlan:
    title: str
    source: Path
    start_s: float | None = None  # None = fichier entier
    end_s: float | None = None


@dataclass
class BookPlan:
    title: str
    author: str
    narrator: str
    chapters: list[ChapterPlan] = field(default_factory=list)
    cover_source: Path | None = None  # image ou fichier audio avec pochette


def plan_from_probe(path: Path, probe: dict, title: str | None, author: str | None,
                    narrator: str | None) -> BookPlan:
    """Construit le plan d'un fichier unique à partir de la sortie ffprobe."""
    tags = {k.lower(): v for k, v in probe.get("format", {}).get("tags", {}).items()}
    plan = BookPlan(
        title=title or tags.get("album") or tags.get("title") or path.stem,
        author=author or tags.get("artist") or tags.get("album_artist") or "",
        narrator=narrator or tags.get("composer") or "",
    )
    chapters = probe.get("chapters") or []
    if chapters:
        for i, ch in enumerate(chapters, 1):
            ctitle = (ch.get("tags") or {}).get("title") or f"Chapitre {i}"
            plan.chapters.append(ChapterPlan(ctitle, path, float(ch["start_time"]), float(ch["end_time"])))
    else:
        plan.chapters.append(ChapterPlan(plan.title, path))
    if any(s.get("disposition", {}).get("attached_pic") for s in probe.get("streams", [])):
        plan.cover_source = path
    return plan


def build_metadata(book_id: str, plan: BookPlan, durations_ms: list[int], cover: str | None,
                   abs_id: str | None) -> dict:
    if not valid_book_id(book_id):
        raise ValueError(f"identifiant invalide : {book_id!r}")
    if not plan.chapters or len(plan.chapters) != len(durations_ms):
        raise ValueError("chapitres incohérents")
    return {
        "format": FORMAT,
        "version": VERSION,
        "id": book_id,
        "title": truncate_utf8(plan.title, TITLE_MAX),
        "author": truncate_utf8(plan.author, AUTHOR_MAX) or None,
        "narrator": truncate_utf8(plan.narrator, AUTHOR_MAX) or None,
        "duration_ms": sum(durations_ms),
        "cover": cover,
        "audiobookshelf_id": abs_id,
        "chapters": [
            {"title": truncate_utf8(c.title, CHAPTER_TITLE_MAX), "file": f"{i:03d}.mp3", "duration_ms": d}
            for i, (c, d) in enumerate(zip(plan.chapters, durations_ms), 1)
        ],
    }


def ffmpeg_audio_args(bitrate: str, sample_rate: int) -> list[str]:
    return ["-map", "0:a:0", "-vn", "-map_metadata", "-1", "-ac", "1", "-ar", str(sample_rate),
            "-c:a", "libmp3lame", "-b:a", bitrate, "-write_xing", "0", "-id3v2_version", "0",
            "-f", "mp3"]


# --- Appels FFmpeg ---------------------------------------------------------

def run(cmd: list[str]) -> str:
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"échec de {cmd[0]} : {res.stderr.strip()[-500:]}")
    return res.stdout


def probe(path: Path) -> dict:
    return json.loads(run(["ffprobe", "-v", "error", "-print_format", "json",
                           "-show_format", "-show_streams", "-show_chapters", str(path)]))


def duration_ms(path: Path) -> int:
    out = run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
               "-of", "default=nw=1:nk=1", str(path)])
    return int(round(float(out.strip()) * 1000))


def plan_input(src: Path, args) -> BookPlan:
    if src.is_dir():
        files = sorted((p for p in src.iterdir() if p.suffix.lower() in AUDIO_EXT), key=lambda p: natural_key(p.name))
        if not files:
            raise SystemExit(f"aucun fichier audio dans {src}")
        first = probe(files[0])
        base = plan_from_probe(files[0], first, args.title, args.author, args.narrator)
        tags_title = lambda p: ({k.lower(): v for k, v in probe(p).get("format", {}).get("tags", {}).items()}
                                .get("title") or p.stem)
        base.title = args.title or (first.get("format", {}).get("tags", {}) or {}).get("album") or src.name
        base.chapters = [ChapterPlan(tags_title(p), p) for p in files]
        images = sorted(p for p in src.iterdir() if p.suffix.lower() in {".jpg", ".jpeg", ".png"})
        base.cover_source = images[0] if images else base.cover_source
        return base
    return plan_from_probe(src, probe(src), args.title, args.author, args.narrator)


def convert_cover(source: Path, dest: Path) -> None:
    vf = (f"scale={SCREEN_W}:{SCREEN_H}:force_original_aspect_ratio=decrease,"
          f"pad={SCREEN_W}:{SCREEN_H}:(ow-iw)/2:(oh-ih)/2:color=black")
    run(["ffmpeg", "-v", "error", "-y", "-i", str(source), "-map", "0:v:0", "-frames:v", "1",
         "-vf", vf, "-pix_fmt", "rgb565le", "-f", "image2", "-c:v", "bmp", str(dest)])


def convert(args) -> Path:
    src = Path(args.input)
    plan = plan_input(src, args)
    sd = Path(args.sd)
    with tempfile.TemporaryDirectory(dir=sd if sd.exists() else None) as tmp:
        work = Path(tmp)
        durations = []
        for i, ch in enumerate(plan.chapters, 1):
            out = work / f"{i:03d}.mp3"
            cmd = ["ffmpeg", "-v", "error", "-y"]
            if ch.start_s is not None:
                cmd += ["-ss", f"{ch.start_s:.3f}", "-to", f"{ch.end_s:.3f}"]
            cmd += ["-i", str(ch.source), *ffmpeg_audio_args(args.bitrate, args.sample_rate), str(out)]
            print(f"  [{i}/{len(plan.chapters)}] {ch.title}")
            run(cmd)
            durations.append(duration_ms(out))  # durée réelle du fichier produit
        cover = None
        if plan.cover_source is not None:
            try:
                convert_cover(plan.cover_source, work / "cover.bmp")
                cover = "cover.bmp"
            except RuntimeError as e:
                print(f"  couverture ignorée : {e}", file=sys.stderr)
        book_id = args.id or make_book_id(plan.title, plan.author, durations)
        meta = build_metadata(book_id, plan, durations, cover, args.abs_id)
        (work / "metadata.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n")

        dest = sd / "audiobooks" / book_id
        if dest.exists():
            if not args.force:
                raise SystemExit(f"{dest} existe déjà (utiliser --force pour remplacer)")
            shutil.rmtree(dest)
        dest.parent.mkdir(parents=True, exist_ok=True)
        # Copie puis renommage : un livre n'apparaît sur la SD qu'une fois complet.
        staging = dest.parent / f".{book_id}.tmp"
        shutil.rmtree(staging, ignore_errors=True)
        shutil.copytree(work, staging)
        os.replace(staging, dest)
    print(f"OK : {dest} ({len(durations)} chapitre(s), {sum(durations) // 1000} s)")
    return dest


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", help="fichier audio ou répertoire de chapitres")
    ap.add_argument("--sd", required=True, help="racine de la carte SD (ou d'un répertoire de test)")
    ap.add_argument("--title")
    ap.add_argument("--author")
    ap.add_argument("--narrator")
    ap.add_argument("--id", help="identifiant imposé ([a-z0-9_-], 32 caractères max)")
    ap.add_argument("--abs-id", help="identifiant d'élément Audiobookshelf")
    ap.add_argument("--bitrate", default="64k")
    ap.add_argument("--sample-rate", type=int, default=44100)
    ap.add_argument("--force", action="store_true", help="remplacer un livre existant")
    args = ap.parse_args(argv)
    if args.id and not valid_book_id(args.id):
        ap.error("--id invalide")
    convert(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())
