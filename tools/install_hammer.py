"""Install a private Orange Box runtime for the Win32 Hammer build."""
import argparse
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
    sample = Path(__file__).with_name("ob_synth_check.vmf")
    if not (maps / sample.name).exists():
        shutil.copyfile(sample, maps / sample.name)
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
    if info.exists() and b'"beta_materials"' in info.read_bytes():
        raise RuntimeError(f"Move the previous {info} aside to generate Orange Box search paths")
    if not info.exists():
        info.write_text('''"GameInfo"
{
    "game" "Half-Life 2"
    "FileSystem"
    {
        "SteamAppId" "220"
        "SearchPaths"
        {
            "Game" "hl2"
            "Game" "|gameinfo_path|../../../ob_content"
            "Game" "platform"
        }
    }
}
''', encoding="ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path, help="Orange Box installation")
    parser.add_argument("source", type=Path, help="SE2007 src_main directory")
    parser.add_argument("--config", choices=["Release", "Debug"], default="Release")
    args = parser.parse_args()
    if not (BUILD / "ob_content/models/error.mdl").is_file():
        parser.error("Import Orange Box resources into build/ob_content first")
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


if __name__ == "__main__":
    main()
