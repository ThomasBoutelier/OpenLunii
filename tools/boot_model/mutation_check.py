# SPDX-License-Identifier: GPL-3.0-only
"""Run targeted boot model mutations in isolated host-only temporary copies."""

from pathlib import Path
import subprocess
import sys
import tempfile


MUTATIONS = (
    ("verify(header, image[HEADER.size:prefix]) is True", "True", "test_verifier_fails_closed"),
    ("header != manifest(", "False and header != manifest(", "test_authenticated_but_ineligible"),
    ("CRC.pack(crc32(body)) !=", "False and CRC.pack(crc32(body)) !=", "test_metadata_crc_and_recovery"),
    ("and digest(image) == identity", "", "test_images_bound_to_record"),
    ("and newer(store.images[target], store.images[r.active])", "and True", "test_stale_pending_release"),
    ("if consumed.latest() != attempted:", "if False:", "test_trial_and_confirmation_cuts"),
    ("if r.phase != PENDING:", "if r.phase == STABLE:", "test_trial_and_watchdog"),
)


def run():
    source = Path(__file__).with_name("boot_model.py").read_text()
    tests = Path(__file__).with_name("test_boot_model.py").read_text()
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp)
        (path / "test_boot_model.py").write_text(tests)
        model = path / "boot_model.py"
        model.write_text(source)
        cmd = [sys.executable, "-B", "-m", "unittest"]
        subprocess.run(cmd + ["test_boot_model"], cwd=temp, check=True)
        for before, after, name in MUTATIONS:
            if source.count(before) != 1:
                raise RuntimeError(f"mutation drift: {before}")
            model.write_text(source.replace(before, after))
            result = subprocess.run(cmd + ["test_boot_model.BootTests." + name],
                                    cwd=temp, capture_output=True, text=True)
            if result.returncode != 1 or "FAIL: " + name not in result.stderr:
                raise RuntimeError(f"{name} did not kill mutation: {before}\n{result.stderr}")
            print(f"Killed by {name}")


if __name__ == "__main__":
    run()
