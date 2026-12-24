"""Restore the Orange Box Highway 17 scenes and missing sound events."""
import argparse
from pathlib import Path

from import_orange_box_boxcar import install
from install_orange_box_eli import collect_scenes, register, sound_entries


MAPS = tuple(f"d2_coast_{i:02}" for i in (1, 3, 4, 5, 7, 8))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    archive = args.installation / "steamapps/half-life 2 content.gcf"
    game = args.build_root / "hl2"
    files, events = collect_scenes(game, archive, MAPS)
    if not any(path.parent == Path("scenes/coast/odessa") for path in files):
        raise ValueError("Missing New Little Odessa scenes")

    scripts = game / "scripts"
    retail = args.build_root / "ob_content/scripts"
    manifest = (scripts / "game_sounds_manifest.txt").read_bytes()
    name = "game_sounds_highway_missing.txt"
    files[Path("scripts") / name] = sound_entries(
        scripts, retail, manifest, events, name, (b"coast.", b"odessa.", b"npc_cranedriver."))
    files[Path("scripts/game_sounds_manifest.txt")] = register(manifest, b"precache_file", name.encode())
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
