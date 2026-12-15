# SPDX-License-Identifier: AGPL-3.0-only
"""Check round-trip fidelity and rejection of stale or unrelated files."""
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from package import CREDIT, MODEL, NAME, NOTICES, collect, create, require


def rejected(action):
    try:
        action()
    except (OSError, ValueError):
        return
    raise AssertionError("Unexpected success")


def exercise(source, target):
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        first, sha = create(source, target, base / "out")
        second, _ = create(source, target, base / "again")
        require(first.read_bytes() == second.read_bytes(), "ZIP not deterministic")
        rejected(lambda: create(source, target, base / "out"))
        with zipfile.ZipFile(first) as z:
            require(sum(name.endswith(".glb") for name in z.namelist()) == 1, "Duplicate or missing runtime model")
            require(set(z.namelist()) == {"INSTALL.md"} | {
                NAME + "/" + n for n in set(collect(source, target)) | NOTICES
            }, "Unexpected binary archive inventory")
            z.extractall(base / "Clean install")
        folder = base / "Clean install" / NAME
        installed = collect(folder, target)
        require(all(installed[k] == v for k, v in collect(source, target).items()), "Extraction changed runtime files")
        require(installed["SOURCE.txt"].startswith(b"Corresponding source: https://github.com/Nyan33/ayaori-ivory-cart/archive/"),
                "Corresponding Source link missing")
        for item in ("editor.json", "manifest.json", MODEL, CREDIT, *sorted(NOTICES)):
            path = folder / item
            previous = path.read_bytes()
            path.write_bytes(previous[:-8])
            rejected(lambda: collect(folder, target))
            path.write_bytes(previous)
        for name in ("extra.sf2", "demo.wav", "private.blend", "generate.py", "editor.json.bak"):
            path = folder / name
            path.write_bytes(b"dummy")
            rejected(lambda: collect(folder, target))
            path.unlink()
        (folder / "resources/extra").mkdir()
        rejected(lambda: collect(folder, target))
        print("Intact package, deterministic archive, stale and extra file checks passed:", sha)


if __name__ == "__main__":
    exercise(Path(sys.argv[1]), sys.argv[2])
