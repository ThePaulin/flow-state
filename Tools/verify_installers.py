"""Inspect generated Unix installers in temporary directories, without installing."""
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def run(*args):
    result = subprocess.run([str(arg) for arg in args], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f"Command failed ({result.returncode}): {args}\n{result.stdout}\n{result.stderr}")
    return result.stdout


def verify_payload(root, build, metadata, mac):
    """Reject unexpected SDK/build files as well as missing or altered products."""
    docs = Path("Library/Application Support/Voice-to-MIDI") if mac else Path("share/doc/voice-to-midi")
    installed = json.loads((root / docs / "installer-version.json").read_text())
    assert installed == metadata, (installed, metadata)
    expected = set()
    pairs = [("Standalone/Voice-to-MIDI.app", "Applications/Voice-to-MIDI.app"),
             ("VST3/Voice-to-MIDI.vst3", "Library/Audio/Plug-Ins/VST3/Voice-to-MIDI.vst3")] if mac else [
             ("Standalone/Voice-to-MIDI", "bin/Voice-to-MIDI"),
             ("VST3/Voice-to-MIDI.vst3", "lib/vst3/Voice-to-MIDI.vst3")]
    if mac and (build / "VoiceMidi_artefacts/Release/AU/Voice-to-MIDI.component").exists():
        pairs.append(("AU/Voice-to-MIDI.component", "Library/Audio/Plug-Ins/Components/Voice-to-MIDI.component"))
    for source, destination in pairs:
        original = build / "VoiceMidi_artefacts/Release" / source
        installed = root / destination
        assert installed.exists(), installed
        source_files = list(original.rglob("*")) if original.is_dir() else [original]
        for source_file in source_files:
            if not source_file.is_file():
                continue
            target = installed / source_file.relative_to(original) if original.is_dir() else installed
            assert source_file.read_bytes() == target.read_bytes(), f"Changed binary/resource: {target}"
            expected.add(target.relative_to(root))
            if source_file.stat().st_mode & 0o111:
                assert target.stat().st_mode & 0o111, f"Lost executable permission: {target}"
        if mac:
            run("codesign", "--verify", "--deep", "--strict", installed)
            info = plistlib.loads((installed / "Contents/Info.plist").read_bytes())
            assert info["CFBundleShortVersionString"] == metadata["version"], info
    assert (root / docs / "THIRD_PARTY_NOTICES.md").is_file()
    assert (root / docs / "USER_GUIDE.md").is_file()
    for path in root.rglob("*"):
        if not path.is_file() or path.relative_to(root) in expected:
            continue
        relative = path.relative_to(root)
        assert relative.is_relative_to(docs) or (not mac and relative == Path("share/applications/voice-to-midi.desktop")), f"Unexpected payload: {relative}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--release-dir", type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    metadata = json.loads((build / "installer-version.json").read_text())
    mac = metadata["platform"] == "macos"
    extensions = ["pkg"] if mac else ["deb", "sh"]
    name = f'Voice-to-MIDI-{metadata["version"]}-{metadata["platform"]}-{metadata["architecture"]}'
    for extension in extensions:
        package = (args.release_dir / f"{name}.{extension}").resolve()
        actual = hashlib.sha256(package.read_bytes()).hexdigest()
        assert Path(f"{package}.sha256").read_text() == f"{actual}  {package.name}\n"
        with tempfile.TemporaryDirectory(prefix="voice-midi-installer-") as directory:
            root = Path(directory)
            if mac:
                expanded = root / "expanded"
                run("pkgutil", "--expand-full", package, expanded)
                # Components occupy separate payload roots. Merge only in the
                # temporary verification directory, leaving system folders alone.
                import shutil
                payload = root / "payload"
                payload.mkdir()
                infos = list(expanded.rglob("PackageInfo"))
                assert infos, "Package has no component receipts"
                for info_file in infos:
                    info = ET.parse(info_file).getroot()
                    assert info.attrib["version"] == metadata["version"], info.attrib
                    assert info.attrib["identifier"].startswith("dev.flowstate.voicemidi.installer."), info.attrib
                    shutil.copytree(info_file.parent / "Payload", payload, dirs_exist_ok=True)
                verify_payload(payload, build, metadata, True)
            elif extension == "deb":
                assert run("dpkg-deb", "-f", package, "Version").strip() == metadata["version"]
                assert run("dpkg-deb", "-f", package, "Depends").strip(), "Missing Linux library dependencies"
                expected_arch = "amd64" if metadata["architecture"] == "x64" else "arm64"
                assert run("dpkg-deb", "-f", package, "Architecture").strip() == expected_arch
                run("dpkg-deb", "-x", package, root)
                verify_payload(root / "usr", build, metadata, False)
                assert {path.name for path in root.iterdir()} == {"usr"}, "Unexpected Debian install root"
            else:
                run("sh", package, f"--prefix={root}", "--exclude-subdir", "--skip-license")
                verify_payload(root, build, metadata, False)
        print(f"Verified {package.name}: checksum, version, paths, permissions, exact binaries and notices")


if __name__ == "__main__":
    main()
