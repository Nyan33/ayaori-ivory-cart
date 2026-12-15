# SPDX-License-Identifier: AGPL-3.0-only
"""Check round-trip fidelity and rejection of stale or unrelated files."""
import io
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from package import CREDIT, MODEL, NAME, NOTICES, ROOT, collect, create, require, source_revision


def rejected(action):
    try:
        action()
    except (OSError, ValueError):
        return
    raise AssertionError("Unexpected success")


def exercise_export():
    if not shutil.which("git"):
        return
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        repository, exported = base / "repo", base / "renamed clean Source code"
        repository.mkdir()
        (repository / "tools").mkdir()
        shutil.copyfile(ROOT / ".gitattributes", repository / ".gitattributes")
        (repository / "tools/source-revision.txt").write_text("$Format:%H$\n", encoding="ascii")
        def git(*args):
            return subprocess.check_output(["git", "-C", str(repository), *args])
        git("init", "-q")
        git("add", ".gitattributes", "tools/source-revision.txt")
        git("-c", "user.name=Archive fixture", "-c", "user.email=fixture@example.invalid",
            "-c", "commit.gpgsign=false", "commit", "-qm", "export revision fixture")
        exact = git("rev-parse", "HEAD").decode("ascii").strip()
        with zipfile.ZipFile(io.BytesIO(git("archive", "--format=zip", "HEAD"))) as z:
            z.extract("tools/source-revision.txt", exported)
        require(not (exported / ".git").exists() and source_revision(exported) == exact,
                "GitHub-style source export did not preserve the exact revision")
        (exported / "tools/source-revision.txt").write_text("$Format:%H$\n", encoding="ascii")
        rejected(lambda: source_revision(exported))
        print("Exact Git archive commit without .git verified")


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
    exercise_export()
    exercise(Path(sys.argv[1]), sys.argv[2])
