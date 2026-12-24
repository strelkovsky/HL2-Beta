"""Restore the Orange Box Highway 17 scenes and missing sound events."""
import argparse
import re
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read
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
    engine = open_gcf(archive.parent / "base source engine 2.gcf")
    rules = read(engine, "scripts/talker/response_rules.txt")
    coast = read(engine, "scripts/talker/npc_citizen_coast.txt")
    criteria = re.findall(rb'(?im)^criterion "ConceptCR[^\r\n]+', rules)
    start = coast.index(b'response "OdessaVillagerResponsePlayerKilledGunship"')
    end = coast.index(b'response "ExitLeadStart"', start)
    reactions = coast[start:end].rsplit(b"}", 1)[0] + b"}\r\n"
    variants = [reactions.replace(b"$gender", gender) for gender in (b"male", b"female")]
    files, events = collect_scenes(game, archive, MAPS, variants)
    if len(criteria) != 3 or not any("nlo_cheer" in p.name for p in files):
        raise ValueError("Missing coast response rules")
    files[Path("scripts/talker/coast_responses.txt")] = b"\r\n".join(criteria) + b"\r\n" + reactions
    path = Path("scripts/talker/response_rules.txt")
    current = (game / path).read_bytes()
    include = b'#include "talker/coast_responses.txt"'
    if include not in current:
        files[path] = current + b"\r\n" + include + b"\r\n"
    if not any(path.parent == Path("scenes/coast/odessa") for path in files):
        raise ValueError("Missing New Little Odessa scenes")

    weapon = read(engine, "scripts/weapon_crossbow.txt")
    if b'XBowBolt' not in weapon or b'v_crossbow.mdl' not in weapon:
        raise ValueError("Unexpected crossbow weapon script")
    files[Path("scripts/weapon_crossbow.txt")] = weapon

    # Keep the primary ammo index shared by our existing inventories and NPCs.
    ar2 = read(engine, "scripts/weapon_ar2.txt")
    if b'"AR2AltFire"' not in ar2 or b'"Weapon_CombineGuard.Special1"' not in ar2:
        raise ValueError("Unexpected AR2 weapon script")
    files[Path("scripts/weapon_ar2.txt")] = re.sub(
        rb'("primary_ammo"\s*)"AR2"', rb'\1"MediumRound"', ar2)

    # Orange Box uses the HalfLife2 glyph Q, not the bracket-only HL2cross font.
    scheme_path = Path("resource/ClientScheme.res")
    scheme = (game / scheme_path).read_bytes()
    if not re.search(rb'(?im)^\s*"?Crosshairs"?\s*\{', scheme):
        original = read(engine, "resource/ClientScheme.res")
        cross = re.search(rb'(?im)^[ \t]*Crosshairs\s*\{\s*"1"\s*\{[^{}]*\}\s*\}', original)
        anchor = re.search(rb'(?im)^[ \t]*WeaponIcons\s*\{', scheme)
        if not cross or not anchor:
            raise ValueError("Missing HUD font definitions")
        block = cross.group().replace(b'"HalfLife2"', b'"HalfLife2OB"')
        scheme = scheme[:anchor.start()] + block + b"\r\n" + scheme[anchor.start():]
    files[scheme_path] = scheme

    for language in ("english", "russian"):
        source = read(engine, f"resource/valve_{language}.txt").decode("utf-16")
        hints = re.findall(r'(?im)^[ \t]*"Valve_Hint_\w+"[ \t]*"[^"\r\n]+"', source)
        if not any("jeepturbo" in h.lower() for h in hints):
            raise ValueError(f"No driving hints in {language}")
        header = f'"lang"\r\n{{\r\n"Language" "{language}"\r\n"Tokens"\r\n{{\r\n'
        files[Path(f"resource/KeyHints_{language}.txt")] = (
            header + "\r\n".join(hints) + "\r\n}\r\n}\r\n").encode("utf-16")

    scripts = game / "scripts"
    retail = args.build_root / "ob_content/scripts"
    manifest = (scripts / "game_sounds_manifest.txt").read_bytes()
    name = "game_sounds_highway_missing.txt"
    files[Path("scripts") / name] = sound_entries(
        scripts, retail, manifest, events, name, (b"coast.", b"odessa.", b"npc_cranedriver.", b"weapon_crossbow.", b"npc_seagull.", b"headcrabcanister.afterlanding",
            b"npc_combineball.", b"weapon_combineguard.special1", b"weapon_irifle.", b"weapon_ar2."))
    files[Path("scripts/game_sounds_manifest.txt")] = register(manifest, b"precache_file", name.encode())
    install(files, game, args.backup)


if __name__ == "__main__":
    main()
