# SPDX-License-Identifier: AGPL-3.0-only
"""Package a local Ivory Cart Release build with a strict, auditable inventory."""
import argparse
import hashlib
import json
import os
import re
import stat
import struct
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NAME = "IvoryCart.ayplug"
PLUGIN = "org.ayaori.ivory-cart"
MODEL = "resources/ivory/IvoryCart.glb"
CREDIT = "resources/ivory/NOTICE"
NOTICES = {"LICENSE", "NOTICE", "LICENSES/GPL-3.0-only.txt", "SOURCE.txt"}
TARGETS = {"windows-x86_64": "dll", "linux-x86_64": "so"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def plain(path):
    if path.is_symlink():
        return False
    info = path.lstat()
    return not (getattr(info, "st_file_attributes", 0) & 0x400)


def read(folder, rel):
    path = folder
    require(plain(folder) and folder.is_dir(), f"Not a local directory: {folder}")
    require(re.fullmatch(r"[a-zA-Z0-9._/-]+", rel) and
            not any(x in (".", "..", "") for x in rel.split("/")), "Unexpected path")
    for item in rel.split("/"):
        path = path / item
        require(plain(path), f"Links not allowed in {rel}")
    require(path.is_file() and 0 < path.stat().st_size <= 64 * 1024**2, f"Bad file: {rel}")
    return path.read_bytes()


def version():
    value = re.search(r"project\(IvoryCart VERSION (\d+\.\d+\.\d+) LANGUAGES", read(ROOT, "CMakeLists.txt").decode())
    require(value, "Missing project version")
    return value.group(1)


def model_path():
    if (ROOT / MODEL).exists() or (ROOT / MODEL).is_symlink():
        return ROOT
    return ROOT.parent / NAME


def check_binary(code, target):
    if target == "windows-x86_64":
        require(code[:2] == b"MZ" and len(code) > 1024, "Expected PE header")
        pos, = struct.unpack_from("<I", code, 60)
        require(code[pos:pos + 6] == b"PE\0\0\x64\x86" and
                struct.unpack_from("<H", code, pos + 22)[0] & 0x2000 and
                code[pos + 24:pos + 26] == b"\x0b\x02", "Expected an x64 PE32+ DLL")
    elif target == "linux-x86_64":
        require(code.startswith(b"\x7fELF\x02\x01") and code[16:20] == b"\x03\0\x3e\0",
                "Expected an x64 ELF shared object")
    else:
        raise ValueError("Unsupported target")


def verify_metadata(raw, expected):
    def dedup(pairs):
        require(len(dict(pairs)) == len(pairs), "Duplicate metadata key")
        return dict(pairs)
    observed = json.loads(raw, object_pairs_hook=dedup)
    require(observed == expected and all(type(observed[k]) is type(v) for k, v in expected.items()),
            "Metadata, module, or resource mismatch")


def collect(folder, target):
    require(folder.name == NAME and plain(folder) and folder.is_dir(), "Expected an intact IvoryCart.ayplug")
    processor = "IvoryCart." + TARGETS[target]
    editor = "IvoryEditor." + TARGETS[target]
    expected = {processor, editor, "manifest.json", "editor.json", MODEL, CREDIT}
    entries = set()
    for path in folder.rglob("*"):
        rel = path.relative_to(folder).as_posix()
        require(plain(path), f"Refuse link in bundle: {rel}")
        if path.is_dir():
            require(rel in ("resources", "resources/ivory", "LICENSES"), f"Unexpected folder: {rel}")
        else:
            entries.add(rel)
    if entries & NOTICES:
        expected |= NOTICES
    require(entries == expected, f"Unexpected or missing bundle files: {entries ^ expected}")
    data = {rel: read(folder, rel) for rel in expected}
    if entries & NOTICES:
        for rel in NOTICES - {"SOURCE.txt"}:
            require(data[rel] == read(ROOT, rel), "Installed license or notice mismatch")
        require(re.fullmatch(
            rb"Corresponding source: https://github.com/Nyan33/ayaori-ivory-cart/archive/[a-f0-9]{40}\.zip\n"
            rb"The release page also provides GitHub's Source code downloads for the exact tag\.\n",
            data["SOURCE.txt"]), "Invalid Corresponding Source link")
    check_binary(data[processor], target)
    check_binary(data[editor], target)
    require(data[MODEL] == read(model_path(), MODEL) and data[CREDIT] == read(ROOT, CREDIT),
            "Use the approved runtime resource and notice")
    digest = sha(data[MODEL])
    require(f'SHA-256: {digest}' in data[CREDIT].decode() and
            f'set(geometry_sha "{digest}")' in read(ROOT, "CMakeLists.txt").decode(), "Resource pin mismatch")
    verify_metadata(data["manifest.json"], dict(
        format="ayplug", abi=2, id=PLUGIN, name="Ivory Cart", vendor="Ayaori",
        version=version(), role="instrument", target=target, module=processor,
        sha256=sha(data[processor]), inputs=0, outputs=2, midi=True))
    verify_metadata(data["editor.json"], dict(
        format="ayeditor", abi=1, id=PLUGIN, backend="qt6-widgets",
        processorSha256=sha(data[processor]), module=editor, sha256=sha(data[editor]),
        asset=MODEL, assetSha256=digest))
    return data


def source_revision(root=None):
    """Use the checkout's HEAD, or git archive's exact exported commit."""
    origin = ROOT if root is None else root
    if (origin / ".git").exists():
        revision = subprocess.check_output(
            ["git", "-C", str(origin), "rev-parse", "HEAD"], text=True).strip()
    else:
        revision = read(origin, "tools/source-revision.txt").decode("ascii").strip()
    require(re.fullmatch(r"[a-f0-9]{40}", revision),
            "No exact source revision; extract GitHub Source code or check out the matching tag.")
    if root is None and os.environ.get("GITHUB_ACTIONS") == "true":
        require((origin / ".git").exists() and revision == os.environ.get("GITHUB_SHA"),
                "CI packaging requires the matching GitHub checkout.")
    return revision


def inventory(folder, target):
    items = {f"{NAME}/{k}": data for k, data in collect(folder, target).items()}
    sources = read(ROOT, "tools/source.list").decode().splitlines()
    require(sources == sorted(set(sources)), "Invalid source list")
    for rel in sources:
        require(rel.endswith((".h", ".hpp", ".cpp", ".py", ".cmake", ".md", ".txt", ".list", ".yml", ".png"))
                or rel in ("LICENSE", "NOTICE", CREDIT, "docs/screenshots/NOTICE"), f"Unknown file: {rel}")
        read(ROOT, rel)
    revision = source_revision()
    for rel in sorted(NOTICES - {"SOURCE.txt"}):
        items[f"{NAME}/{rel}"] = read(ROOT, rel)
    items[f"{NAME}/SOURCE.txt"] = (
        f"Corresponding source: https://github.com/Nyan33/ayaori-ivory-cart/archive/{revision}.zip\n"
        "The release page also provides GitHub's Source code downloads for the exact tag.\n"
    ).encode("ascii")
    items["INSTALL.md"] = read(ROOT, "INSTALL.md")
    return items


def verify(archive, expected):
    with zipfile.ZipFile(archive) as z:
        require(z.namelist() == sorted(expected), "ZIP entries do not match the inventory")
        for info in z.infolist():
            require(stat.S_ISREG(info.external_attr >> 16) and
                    info.file_size == len(expected[info.filename]) and
                    z.read(info) == expected[info.filename], f"ZIP mismatch: {info.filename}")


def create(folder, target, dest):
    items = inventory(folder, target)
    name = f"IvoryCart-{version()}-{target}.zip"
    dest.mkdir(parents=True, exist_ok=True)
    require(plain(dest), "Use a local output directory")
    archive, checksum = dest / name, dest / (name + ".sha256")
    require(not any(p.exists() or p.is_symlink() for p in (archive, checksum)),
            "Choose a new output directory; release files are never overwritten.")
    with zipfile.ZipFile(archive, mode="x", compression=zipfile.ZIP_DEFLATED) as z:
        for path, data in sorted(items.items()):
            info = zipfile.ZipInfo(path, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = (stat.S_IFREG | 0o644) << 16
            z.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    verify(archive, items)
    digest = sha(archive.read_bytes())
    with checksum.open("xb") as out:
        out.write(f"{digest}  {name}\n".encode("ascii"))
    return archive, digest


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("target", choices=TARGETS)
    parser.add_argument("dest", type=Path)
    args = parser.parse_args()
    zip_path, pin = create(args.folder, args.target, args.dest)
    print(f"{pin}  {zip_path}")
