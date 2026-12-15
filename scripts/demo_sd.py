# SPDX-License-Identifier: GPL-3.0-only
"""Crée deux livres sonores avec couvertures pour essayer le simulateur."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    if not shutil.which("ffmpeg") or not shutil.which("ffprobe"):
        sys.exit("La SD de démonstration nécessite ffmpeg et ffprobe.")
    root = Path(__file__).resolve().parents[1]
    sd = Path(sys.argv[1]).resolve()
    for book_id, title, freq in [("sons-graves", "Les sons graves", 220),
                                 ("sons-aigus", "Les sons aigus", 660)]:
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)
            for i, name in enumerate(["La première note", "La deuxième note"]):
                subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                                f"sine=frequency={freq*(i+1)}:duration=12",
                                str(src / f"{i+1} {name}.wav")], check=True)
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                            "testsrc2=size=320x240:rate=1", "-ss", str(freq // 220),
                            "-frames:v", "1", str(src / "illustration.png")], check=True)
            subprocess.run([sys.executable, root / "tools/audiobook-converter/ol_convert.py",
                            src, "--sd", sd, "--title", title, "--author", "OpenLunii",
                            "--id", book_id, "--force"], check=True)
            if not (sd / "audiobooks" / book_id / "cover.bmp").is_file():
                sys.exit("La conversion de la couverture a échoué.")


if __name__ == "__main__":
    main()
