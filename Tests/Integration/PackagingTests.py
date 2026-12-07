"""Stage named installer components in a disposable root; never install globally."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile


def tree_hashes(root):
    return {
        str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in root.rglob("*") if path.is_file()
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--config", required=True)
    parser.add_argument("--platform", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--au", choices=["0", "1"], required=True)
    args = parser.parse_args()
    guard = Path(__file__).resolve().parents[2] / "cmake/packaging/PackageConfig.cmake"
    rejected = subprocess.run([args.cmake, "-DCPACK_BUILD_CONFIG=Debug", "-P", str(guard)],
                              capture_output=True, text=True)
    assert rejected.returncode != 0 and "Installers require Release binaries" in rejected.stderr, rejected
    disguised_debug = subprocess.run([args.cmake, "-DCPACK_BUILD_CONFIG=Release",
                                      "-DCPACK_VOICE_MIDI_BUILD_TYPE=Debug", "-P", str(guard)],
                                     capture_output=True, text=True)
    assert disguised_debug.returncode != 0 and "CMAKE_BUILD_TYPE=Release" in disguised_debug.stderr, disguised_debug
    artifacts = args.build_dir / "VoiceMidi_artefacts" / args.config
    mac = args.platform == "macos"
    app = "Voice-to-MIDI.app" if mac else "Voice-to-MIDI.exe" if args.platform == "windows" else "Voice-to-MIDI"
    plugin = "Voice-to-MIDI.vst3"
    app_destination = Path("Applications") if mac else Path("bin")
    plugin_destination = Path("Library/Audio/Plug-Ins/VST3") if mac else Path("VST3") if args.platform == "windows" else Path("lib/vst3")
    docs = Path("Library/Application Support/Voice-to-MIDI") if mac else Path("docs") if args.platform == "windows" else Path("share/doc/voice-to-midi")
    components = ["Standalone", "VST3", "PackagingDocs"]
    if args.au == "1":
        components.append("AU")
    with tempfile.TemporaryDirectory(prefix="voice-midi-package-") as directory:
        stage = Path(directory)
        for component in components:
            subprocess.run([args.cmake, "--install", str(args.build_dir), "--config", args.config,
                            "--prefix", str(stage), "--component", component], check=True,
                           stdout=subprocess.DEVNULL)
        for source, destination in [(artifacts / "Standalone" / app, stage / app_destination / app),
                                    (artifacts / "VST3" / plugin, stage / plugin_destination / plugin)]:
            assert source.exists() and destination.exists(), (source, destination)
            if source.is_dir():
                assert tree_hashes(source) == tree_hashes(destination), f"Bundle content changed: {source}"
            else:
                assert source.read_bytes() == destination.read_bytes(), "Standalone changed during install"
        if args.au == "1":
            source_au = artifacts / "AU/Voice-to-MIDI.component"
            installed_au = stage / "Library/Audio/Plug-Ins/Components/Voice-to-MIDI.component"
            assert source_au.is_dir() and installed_au.is_dir()
            assert tree_hashes(source_au) == tree_hashes(installed_au)
        metadata = json.loads((stage / docs / "installer-version.json").read_text())
        assert metadata["version"] == args.version and metadata["platform"] == args.platform, metadata
        assert (stage / docs / "THIRD_PARTY_NOTICES.md").is_file()
        assert (stage / docs / "USER_GUIDE.md").is_file()
        assert (stage / docs / "licenses/JUCE-LICENSE.md").is_file()
        assert (stage / docs / "licenses/juce/juce_graphics/fonts/harfbuzz/COPYING").is_file()
        if args.platform == "linux":
            assert (stage / "share/applications/voice-to-midi.desktop").is_file()
        files = tree_hashes(stage)
        assert files and not any("VoiceMidiTests" in path or "SharedCode" in path for path in files)
        print(f"Staged {len(files)} files; bundles byte-identical; version {args.version}; no global installation")


if __name__ == "__main__":
    main()
