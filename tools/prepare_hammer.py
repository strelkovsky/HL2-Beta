"""Stage the SE2007 headers, shared sources and Win32 libraries for Hammer."""
import argparse
import shutil
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
OUT = REPO / "build" / "hammer"
PROJECTS = ("hammer/hammer_dll.vcxproj", "hammer_launcher/hammer_launcher.vcxproj",
            "hammer_filesystem/hammer_filesystem.vcxproj")


def sdk_files(root: Path) -> set[Path]:
    files = set()
    for folder in ("public", "common", "game/shared", "utils/common"):
        for path in (root / folder).rglob("*"):
            if path.suffix.lower() in {".h", ".inl", ".inc", ".hpp"} and path.is_file():
                files.add(path.relative_to(root))

    # Keep the list of shared translation units and libraries in the projects.
    for project in PROJECTS:
        tree = ET.parse(REPO / "src_main" / project)
        for item in tree.iterfind(".//{*}ClCompile[@Include]"):
            name = item.get("Include")
            prefix = "$(SE2007Root)\\"
            if name.startswith(prefix):
                files.add(Path(name[len(prefix):]))
        for item in tree.iterfind(".//{*}Link/{*}AdditionalDependencies"):
            for name in item.text.split(";"):
                if name.endswith(".lib") and name != "shell32.lib":
                    folder = "common" if name == "jpeglib.lib" else "public"
                    files.add(Path("lib") / folder / name)
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="SE2007 src_main directory")
    parser.add_argument("--runtime", type=Path, help="Orange Box bin directory for the DLL load test")
    args = parser.parse_args()
    root = args.source.resolve()
    if not (root / "public" / "IHammer.h").is_file():
        parser.error(f"Cannot find public/IHammer.h in {root}")

    files = sdk_files(root)
    copies = [(root / rel, OUT / "sdk" / rel) for rel in sorted(files)]
    if args.runtime:
        for config in ("Debug", "Release"):
            for name in ("tier0.dll", "vstdlib.dll", "parsifal.dll"):
                copies.append((args.runtime / name, OUT / config / "bin" / name))

    for src, dst in copies:
        if not src.is_file():
            parser.error(f"Missing dependency: {src}")
    for src, dst in copies:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
    print(f"Prepared {len(files)} SDK files in {OUT / 'sdk'}")


if __name__ == "__main__":
    main()
