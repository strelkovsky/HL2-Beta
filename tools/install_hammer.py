"""Install a private Orange Box runtime for the Win32 Hammer build."""
import argparse
import re
import shutil
from pathlib import Path, PurePosixPath

from sourcepp import vpkpp

BUILD = Path(__file__).resolve().parents[1] / "build"
MODULES = (
    "tier0 vstdlib parsifal materialsystem inputsystem studiorender vphysics "
    "datacache vguimatsurface vgui2 shaderapidx9 stdshader_dbg stdshader_dx6 "
    "stdshader_dx7 stdshader_dx8 stdshader_dx9 unicode steam_api xinput1_3 "
    "FileSystemOpenDialog"
).split()


def extract(filename, target, prefixes):
    entries = []
    archive = vpkpp.GCF.open(str(filename), lambda name, entry: entries.append(name))
    if not archive:
        raise RuntimeError(f"Cannot open {filename}")
    count = 0
    for name in entries:
        if not name.lower().startswith(prefixes):
            continue
        path = PurePosixPath(name)
        dest = target.joinpath(*path.parts).resolve()
        if not dest.is_relative_to(target):
            raise ValueError(name)
        data = archive.read_entry(name)
        if data is None:
            raise RuntimeError(f"Missing {name} in {filename}")
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        count += 1
    print(f"{filename.name}: {count} files")


def configure(base):
    game = base / "hl2"
    maps = base / "mapsrc"
    maps.mkdir(exist_ok=True)
    config = base / "bin/GameConfig.txt"
    if not config.exists():
        # Keep model and UI materials out of the brush browser, as in the SDK.
        excluded = "console debug detail engine hlmv hud particle models vgui voice".split()
        filters = "\n".join(f'                "-MaterialExcludeDir{i}" "{name}"'
                            for i, name in enumerate(excluded))
        config.write_text(f'''"Configs"
{{
    "SDKVersion" "3"
    "Games"
    {{
        "Half-Life 2"
        {{
            "GameDir" "{game}"
            "hammer"
            {{
                "GameData0" "{base / 'bin' / 'halflife2.fgd'}"
                "TextureFormat" "5"
                "MapFormat" "4"
                "DefaultTextureScale" "0.25"
                "DefaultLightmapScale" "16"
                "DefaultSolidEntity" "func_detail"
                "DefaultPointEntity" "info_player_start"
                "CordonTexture" "tools/toolsskybox"
                "GameExe" "{BUILD / 'hl2.exe'}"
                "MapDir" "{maps}"
                "BSPDir" "{BUILD / 'hl2' / 'maps'}"
                "BSP" "vbsp.exe"
                "Vis" "vvis.exe"
                "Light" "vrad.exe"
                "MaterialExcludeCount" "{len(excluded)}"
{filters}
            }}
        }}
    }}
}}
''', encoding="mbcs")
    info = game / "gameinfo.txt"
    if not info.exists():
        info.write_text('''"GameInfo"
{
    "game" "Half-Life 2"
    "FileSystem"
    {
        "SteamAppId" "220"
        "SearchPaths"
        {
            "Game" "|gameinfo_path|."
            "Game" "../../hl2"
            "Game" "../../ob_content"
            "Game" "beta_materials"
            "Game" "../../platform"
        }
    }
}
''', encoding="ascii")


def install_maps(base, source):
    # Use copies. Only bring in missing brush textures, never the older MDL format.
    roots = (base / "hl2", BUILD / "hl2", BUILD / "ob_content")
    materials = source.parent / "materials"
    fallback = base / "beta_materials/materials"
    for src in source.glob("*.vmf"):
        vmf = base / "mapsrc" / src.name
        if not vmf.exists():
            shutil.copyfile(src, vmf)
        names = set(re.findall(r'"material"\s+"([^"]+)"', vmf.read_text("latin1"), re.I))
        for name in names:
            if not re.fullmatch(r"[\w /-]+", name):
                continue
            for suffix in (".vmt", ".vtf"):
                path = Path(name + suffix)
                if path.is_absolute() or path.root or any((root / "materials" / path).exists() for root in roots):
                    continue
                dest = fallback / path
                if (materials / path).is_file() and not dest.exists():
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(materials / path, dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path, help="Orange Box installation")
    parser.add_argument("source", type=Path, help="SE2007 src_main directory")
    parser.add_argument("--config", choices=["Release", "Debug"], default="Release")
    parser.add_argument("--maps", type=Path, help="Copy beta VMFs with missing brush materials")
    args = parser.parse_args()
    if args.maps and not args.maps.is_dir():
        parser.error(f"Cannot find {args.maps}")
    base = BUILD / "hammer" / args.config
    out = base / "bin"
    out.mkdir(parents=True, exist_ok=True)
    runtime = args.installation / "Source 2007 Binaries" / "bin"
    for module in MODULES:
        shutil.copyfile(runtime / f"{module}.dll", out / f"{module}.dll")
    for fgd in ("base.fgd", "halflife2.fgd"):
        shutil.copyfile(args.source.parent / "game" / "bin" / fgd, out / fgd)
    if (BUILD / "bin/filters").is_dir():
        shutil.copytree(BUILD / "bin/filters", out / "filters", dirs_exist_ok=True)

    archives = args.installation / "steamapps"
    material_dirs = tuple("hl2/materials/" + folder + "/" for folder in
                          ("editor", "debug", "tools", "engine"))
    for name in ("source materials.gcf", "source 2007 shared materials.gcf"):
        extract(archives / name, base, material_dirs)
    extract(archives / "source 2007 binaries.gcf", base, (
        "hl2/shaders/", "hl2/resource/sourcescheme.res", "platform/resource/",
        "platform/materials/", "bin/dxsupport.cfg", "hl2/scripts/surfaceproperties",
    ))
    configure(base)
    if args.maps:
        install_maps(base, args.maps)


if __name__ == "__main__":
    main()
