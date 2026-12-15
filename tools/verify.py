# SPDX-License-Identifier: AGPL-3.0-only
"""Load an extracted release in the native window test and the pinned SDK host."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from package import NOTICES, NAME, ROOT, TARGETS, collect, create, require, sha, version


REFERENCE = "de7101030157652eaa97f754b31d0857cce4505e"
WINDOWS = sys.platform == "win32"
TARGET = "windows-x86_64" if WINDOWS else "linux-x86_64"
SUFFIX = ".exe" if WINDOWS else ""


def output(*args):
    return subprocess.check_output(args, timeout=180)


def run(*args):
    print("+", *args, flush=True)
    subprocess.run(args, check=True, timeout=180)


def check_source(reference):
    rev = output("git", "-C", reference, "rev-parse", "HEAD").decode().strip()
    require(rev == REFERENCE, "Reference SDK changed")
    vendor = ROOT / "sdk/vendor"
    checked = 0
    for local, remote, files in [("include/ayaori", "include/ayaori", "*.h"),
                                 ("lib/cmake/AyaoriSDK", "cmake", "*.cmake")]:
        for filename in (vendor / local).glob(files):
            require(filename.read_bytes() == output("git", "-C", reference, "show",
                                                     f"{REFERENCE}:{remote}/{filename.name}"),
                    "Unexpected changes in the SDK subset")
            checked += 1
    require(checked == 7, "Unexpected vendor inventory")
    if os.getenv("GITHUB_ACTIONS") == "true":
        require(output("git", "-C", ROOT, "rev-parse", "HEAD").decode().strip() == os.environ["GITHUB_SHA"],
                "Unexpected checkout")
        ref = os.environ["GITHUB_REF"]
        if ref.startswith("refs/tags/"):
            require(ref == "refs/tags/v" + version(), "Tag must match the project version")
        tracked = set(output("git", "-C", ROOT, "ls-files").decode().splitlines())
        listed = set((ROOT / "tools/source.list").read_text().splitlines())
        require(tracked == listed | {".gitignore", ".gitattributes", "resources/ivory/IvoryCart.glb"},
                "Public tree differs from the release inventory")


def validate(args):
    require(sys.platform in ("win32", "linux"), "Run on Windows or Linux x86-64")
    check_source(args.sdk)
    os.environ["QT_QPA_PLATFORM"] = "offscreen"
    compiled = args.build.resolve()
    kit = args.sdk_build.resolve()
    tools = kit / "Release" if WINDOWS else kit
    examples = kit / "examples/Release" if WINDOWS else kit / "examples"
    trimbundle = examples / "Trim.ayplug"
    trimsha = Path(str(trimbundle) + ".sha256").read_text().strip()
    module = "IvoryCart." + TARGETS[TARGET]
    original = compiled / NAME
    trusted = collect(original, TARGET)
    processor = compiled / ("test_processor" + SUFFIX)
    viewer = compiled / ("test_editor" + SUFFIX)
    driver = tools / ("ayplug" + SUFFIX)

    # The SDK requires a canonical directory spelling. On Windows the
    # runner's default TEMP may contain an 8.3 alias (for example RUNNER~1).
    # Make the clean install beside the build, and resolve it before use.
    with tempfile.TemporaryDirectory(prefix="ivory-release-check-", dir=compiled.parent) as temp:
        stage = Path(temp).resolve(strict=True)
        archive, digest = create(original, TARGET, stage / "archives")
        install = stage / "Clean install"
        with zipfile.ZipFile(archive) as z:
            z.extractall(install)
        plugin = install / NAME
        collect_installed = collect(plugin, TARGET)
        require(set(collect_installed) == set(trusted) | NOTICES and
                all(collect_installed.get(k) == v for k, v in trusted.items()), "Installed tree mismatch")
        run(processor, plugin, "identity")
        run(viewer, plugin)
        source_pin = sha(trusted[module])
        run(driver, "probe", plugin, source_pin)
        fixture = stage / "Two programs.sf2"
        run(processor, plugin, "fixture", fixture)
        key = output(driver, "import", stage, fixture).decode().strip()
        require(key == sha(fixture.read_bytes()), "SDK media digest mismatch")

        def render(name, *options):
            path = stage / (name + ".wav")
            run(driver, "render", plugin, source_pin, trimbundle, trimsha,
                path, "--project", stage, *options)
            wav = path.read_bytes()
            require(len(wav) == 816044 and wav[:4] == b"RIFF", "Unexpected SDK render")
            return wav[44:]

        saved = stage / "Session.aypair"
        dry = render("unbound")
        take = render("take", "--bank", "source", key, "--set", "source", "9409", "135", "--save", saved)
        restored = render("restored", "--load", saved)
        edited = render("edited", "--load", saved, "--at", "48000", "source", "9405", "5")
        require(not any(dry) and any(take), "Missing or unexpected output")
        require(take == restored, "Recall changed the audio")
        require(take[:48000 * 4] == edited[:48000 * 4] and edited != take, "Automation timing error")
        require(sha(archive.read_bytes()) == digest, "ZIP changed during verification")
        args.dest.mkdir(parents=True, exist_ok=False)
        shutil.copyfile(archive, args.dest / archive.name)
        checksum = Path(str(archive) + ".sha256")
        shutil.copyfile(checksum, args.dest / checksum.name)
        print(f"Verified {digest}  {archive.name}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--sdk", type=Path, required=True)
    cli.add_argument("--sdk-build", type=Path, required=True)
    cli.add_argument("--build", type=Path, required=True, help="directory containing the built .ayplug")
    cli.add_argument("--dest", type=Path, required=True, help="new directory for verified assets")
    validate(cli.parse_args())
