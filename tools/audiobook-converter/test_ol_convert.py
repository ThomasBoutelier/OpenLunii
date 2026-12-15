# SPDX-License-Identifier: GPL-3.0-only
"""Tests de l'outil d'import. Les tests de bout en bout nécessitent ffmpeg ;
s'il a été compilé, le simulateur valide en plus que le firmware accepte le
résultat (contrat de format partagé Python <-> C)."""
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

_spec = importlib.util.spec_from_file_location("ol_convert", Path(__file__).with_name("ol_convert.py"))
conv = importlib.util.module_from_spec(_spec)
sys.modules["ol_convert"] = conv
_spec.loader.exec_module(conv)

ROOT = Path(__file__).resolve().parents[2]
SIM = ROOT / "build" / "host" / "openlunii_sim"
HAS_FFMPEG = shutil.which("ffmpeg") and shutil.which("ffprobe")


class PureTests(unittest.TestCase):
    def test_slugify(self):
        self.assertEqual(conv.slugify("Le Petit Prince — Édition 2"), "le-petit-prince-edition-2")
        self.assertEqual(conv.slugify("!!!"), "")

    def test_book_id_is_stable_valid_and_bounded(self):
        a = conv.make_book_id("Un titre très long " * 5, "Auteur", [1000, 2000])
        self.assertEqual(a, conv.make_book_id("Un titre très long " * 5, "Auteur", [1000, 2000]))
        self.assertNotEqual(a, conv.make_book_id("Un titre très long " * 5, "Auteur", [1000, 2001]))
        self.assertTrue(conv.valid_book_id(a))
        self.assertLessEqual(len(a), conv.ID_MAX)
        self.assertTrue(conv.valid_book_id(conv.make_book_id("???", "", [1])))

    def test_valid_book_id(self):
        self.assertFalse(conv.valid_book_id("../x"))
        self.assertFalse(conv.valid_book_id("A"))
        self.assertFalse(conv.valid_book_id("a" * 33))
        self.assertTrue(conv.valid_book_id("a" * 32))

    def test_truncate_utf8_never_splits_chars(self):
        t = conv.truncate_utf8("é" * 40, 47)
        self.assertLessEqual(len(t.encode()), 47)
        t.encode().decode()  # ne lève pas

    def test_natural_sort(self):
        names = ["chap10.mp3", "chap2.mp3", "chap1.mp3"]
        self.assertEqual(sorted(names, key=conv.natural_key), ["chap1.mp3", "chap2.mp3", "chap10.mp3"])

    def test_plan_from_probe_with_chapters(self):
        probe = {
            "format": {"tags": {"album": "Mon livre", "artist": "Moi"}},
            "streams": [{"codec_type": "audio"}, {"codec_type": "video", "disposition": {"attached_pic": 1}}],
            "chapters": [
                {"start_time": "0.0", "end_time": "10.5", "tags": {"title": "Début"}},
                {"start_time": "10.5", "end_time": "20.0", "tags": {}},
            ],
        }
        plan = conv.plan_from_probe(Path("x.m4b"), probe, None, None, None)
        self.assertEqual(plan.title, "Mon livre")
        self.assertEqual(plan.author, "Moi")
        self.assertEqual([c.title for c in plan.chapters], ["Début", "Chapitre 2"])
        self.assertEqual(plan.chapters[1].start_s, 10.5)
        self.assertEqual(plan.cover_source, Path("x.m4b"))

    def test_build_metadata_contract(self):
        plan = conv.BookPlan("Titre", "", "", [conv.ChapterPlan("c1", Path("a")), conv.ChapterPlan("c2", Path("b"))])
        meta = conv.build_metadata("titre-1234", plan, [1000, 2500], None, None)
        self.assertEqual(meta["format"], "openlunii-book")
        self.assertEqual(meta["version"], 1)
        self.assertIsNone(meta["author"])
        self.assertEqual(meta["duration_ms"], 3500)
        self.assertEqual([c["file"] for c in meta["chapters"]], ["001.mp3", "002.mp3"])
        with self.assertRaises(ValueError):
            conv.build_metadata("Bad/Id", plan, [1, 2], None, None)


@unittest.skipUnless(HAS_FFMPEG, "ffmpeg/ffprobe absents")
class EndToEndTests(unittest.TestCase):
    def test_m4b_with_chapters_and_cover(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            # Fabrique un M4B de 2 chapitres avec pochette intégrée.
            (tmp / "chapters.txt").write_text(
                ";FFMETADATA1\ntitle=Livre test\nartist=Auteur Test\n"
                "[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=2000\ntitle=Premier\n"
                "[CHAPTER]\nTIMEBASE=1/1000\nSTART=2000\nEND=5000\ntitle=Second\n")
            ff = ["ffmpeg", "-v", "error", "-y"]
            subprocess.run(ff + ["-f", "lavfi", "-i", "sine=f=440:d=5", "-c:a", "aac",
                                 str(tmp / "audio.m4a")], check=True)
            subprocess.run(ff + ["-f", "lavfi", "-i", "color=c=red:s=200x300", "-frames:v", "1",
                                 str(tmp / "cover.jpg")], check=True)
            subprocess.run(ff + ["-i", str(tmp / "audio.m4a"), "-i", str(tmp / "cover.jpg"),
                                 "-i", str(tmp / "chapters.txt"), "-map", "0:a", "-map", "1:v",
                                 "-map_metadata", "2", "-map_chapters", "2", "-c", "copy",
                                 "-disposition:v", "attached_pic", str(tmp / "book.m4b")], check=True)
            sd = tmp / "sd"
            sd.mkdir()
            dest = conv.convert(conv_args(tmp / "book.m4b", sd))
            meta = json.loads((dest / "metadata.json").read_text())
            self.assertEqual(meta["title"], "Livre test")
            self.assertEqual([c["title"] for c in meta["chapters"]], ["Premier", "Second"])
            self.assertAlmostEqual(meta["chapters"][0]["duration_ms"], 2000, delta=100)
            self.assertAlmostEqual(meta["chapters"][1]["duration_ms"], 3000, delta=100)
            self.assertEqual(meta["cover"], "cover.bmp")
            bmp = (dest / "cover.bmp").read_bytes()
            self.assertEqual(bmp[:2], b"BM")
            self.assertEqual(int.from_bytes(bmp[18:22], "little"), 320)
            self.assertEqual(int.from_bytes(bmp[28:30], "little"), 16)  # RGB565
            # Mono, CBR, sans ID3 : premier octet = synchro de trame MP3.
            mp3 = (dest / "001.mp3").read_bytes()
            self.assertEqual(mp3[0], 0xFF)
            self.assertEqual(mp3[1] & 0xE0, 0xE0)
            if SIM.exists():
                out = subprocess.run([str(SIM), str(sd)], input="q\n", capture_output=True, text=True)
                self.assertIn("1 livre(s), 0 rejeté(s)", out.stdout)
            # Réimport sans --force : refusé ; avec --force : accepté.
            with self.assertRaises(SystemExit):
                conv.convert(conv_args(tmp / "book.m4b", sd))
            conv.convert(conv_args(tmp / "book.m4b", sd, force=True))


def conv_args(src, sd, force=False):
    import argparse
    return argparse.Namespace(input=str(src), sd=str(sd), title=None, author=None, narrator=None, id=None,
                              abs_id=None, bitrate="64k", sample_rate=44100, force=force)


if __name__ == "__main__":
    unittest.main()
