"""Install the Orange Box Sandtraps scenes and the antlion surface used on the coast."""
import argparse
import re
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read
from install_orange_box_eli import collect_scenes, register, sound_entries


MAPS = tuple(f"d2_coast_{i:02}" for i in range(9, 13))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("--backup", required=True, type=Path)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    args = parser.parse_args()
    archives = args.installation / "steamapps"
    game = args.build_root / "hl2"
    speech = read(open_gcf(archives / "base source engine 2.gcf"), "scripts/talker/npc_vortigaunt.txt")
    lines = re.findall(rb'"scenes/coast/bugbait/[^"]+\.vcd"', speech, re.I)
    if not any(b"vort_extract01" in line for line in lines):
        raise ValueError("Missing extraction speech")
    files, events = collect_scenes(game, archives / "half-life 2 content.gcf", MAPS, lines)
    scripts = game / "scripts"
    retail = args.build_root / "ob_content/scripts"
    manifest = (scripts / "game_sounds_manifest.txt").read_bytes()
    name = "game_sounds_sandtraps_missing.txt"
    files[Path("scripts") / name] = sound_entries(
        scripts, retail, manifest, events, name, (b"coast.", b"npc_vortigaunt.", b"weapon_bugbait."))
    files[Path("scripts/game_sounds_manifest.txt")] = register(manifest, b"precache_file", name.encode())

    # This engine reads one surface file. Preserve existing indices and append
    # the Orange Box material after its base "sand" has been defined.
    engine = open_gcf(archives / "base source engine 2.gcf")
    definitions = read(engine, "scripts/surfaceproperties_hl2.txt")
    pattern = rb'(?im)^[ \t]*"antlionsand"\s*\{[^{}]*\}'
    sand = re.search(pattern, definitions)
    if not sand or b'"N"' not in sand.group():
        raise ValueError("Missing antlion sand material")
    path = Path("scripts/surfaceproperties.txt")
    data = (game / path).read_bytes()
    if not re.search(pattern, data):
        data += b"\r\n\r\n" + sand.group() + b"\r\n"
    files[path] = data
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
