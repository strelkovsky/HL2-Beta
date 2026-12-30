"""Run from an x86 VS developer prompt after building the launcher and game DLLs.
python src_main/launcher/tests/launcher_test.py [directory containing hl2.exe and bin/launcher.dll]
"""
from pathlib import Path
import lzma
import os
import re
import shutil
import subprocess
import sys
import tempfile
import struct
import zipfile
import zlib

src = Path(__file__).resolve().parents[2]
build = src.parent / "build"
candidate = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else build
modules = ["filesystem_stdio", "materialsystem", "datacache", "studiorender", "soundemittersystem", "scenefilecache", "vphysics", "valve_avi", "binkw32", "engine", "inputsystem", "vgui2", "vguimatsurface",
           "shaderapidx9", "shaderapidx12", "shaderapivulkan", "shaderapiempty", "stdshader_dbg",
           "stdshader_dx6", "stdshader_dx8", "stdshader_dx9", "stdshader_hdr_dx9"]


def run(*args, expected="", env=None, calls=None, exe=None):
    exe = exe or root / "hl2.exe"
    process = subprocess.run([exe, *args], cwd=work, capture_output=True,
                             env={**os.environ, **(env or {})}, timeout=15)
    log = (exe.parent / "launcher.log").read_text(encoding="mbcs")
    assert process.returncode == int(bool(expected)), (process.returncode, process.stderr, log)
    assert expected in log and log.rstrip().endswith("Exit " + str(process.returncode)), log
    if calls is not None:
        assert re.findall(rb"\[([a-zA-Z]+)\]", process.stderr) == calls, (process.stderr, log)
    pending = []
    for line in log.splitlines():
        if "] Load " in line:
            pending.append(Path(line.split("] Load ")[1].split(" [")[0]).name)
        if "] FAILED Load:" in line:
            pending.pop()
        if "] Unload " in line:
            assert pending.pop() == line.split("] Unload ")[1], log
    assert not pending, log
    return log


with tempfile.TemporaryDirectory(prefix="Cabinet test ") as temp:
    work = Path(temp)
    root = work / "game"
    binary = root / "bin"
    binary.mkdir(parents=True)
    (work / "content root").mkdir()
    shutil.copyfile(candidate / "hl2.exe", root / "hl2.exe")
    shutil.copyfile(candidate / "bin/launcher.dll", binary / "launcher.dll")
    for module in ["tier0", "vstdlib", *modules]:
        source = candidate if (candidate / "bin" / (module + ".dll")).exists() else build
        shutil.copyfile(source / "bin" / (module + ".dll"), binary / (module + ".dll"))
    lib = candidate / "lib" / "Release"
    if not (lib / "vstdlib.lib").exists():
        lib = candidate / "lib" / "Debug"
    subprocess.run(["cl", "/nologo", "/EHsc", "/MDd" if lib.name == "Debug" else "/MD", "/LD", "/I" + str(src / "public"), "/I" + str(src / "common"),
                    Path(__file__).with_suffix(".cpp"), src / "public/bitbuf.cpp", lib / "tier1.lib", lib / "vstdlib.lib", lib / "tier0.lib", "user32.lib",
                    "/Fe:test_engine.dll"], cwd=work, check=True)

    run("-basedir", "+map", "test", expected="-basedir requires", env={"PATH": os.environ["PATH"] + ";C:\\short" * 550})
    run("-basedir", "missing", expected="Base directory does not exist")
    run("-game", "-windowed", expected="-game requires")
    # A valid DLL without a CreateInterface export.
    (work / "no_factory.cpp").write_text('extern "C" __declspec(dllexport) int Test() { return 0; }')
    subprocess.run(["cl", "/nologo", "/MD", "/LD", "no_factory.cpp"], cwd=work, check=True)
    shutil.copyfile(work / "no_factory.dll", binary / "filesystem_steam.dll")
    run("-steamlocal", expected="FAILED CreateInterface export missing")
    (binary / "filesystem_steam.dll").unlink()
    run("-steam", expected="FAILED Load")
    run("-game", "x" * 270, expected="Game directory is too long")
    log = run(expected="FAILED Init", env={"fs_log": str(work / "absent" / "log.txt")})
    assert "] Shutdown " not in log, log

    for module in ("inputsystem.dll", "datacache.dll", "studiorender.dll", "vphysics.dll", "valve_avi.dll"):
        (binary / module).rename(work / module)
        run(expected="FAILED Load: " + module, calls=[])
        (work / module).rename(binary / module)

    (binary / "vgui2.dll").rename(work / "real_vgui2.dll")
    # Load the real engine factory but stop before entering the game.
    shutil.copyfile(work / "test_engine.dll", binary / "vgui2.dll")
    log = run(expected="FAILED Connect", env={"TEST_INCOMPLETE_VGUI": "1", "TEST_NO_ENGINE": "1"})
    assert "Ready engine.dll [VENGINE_LAUNCHER_API_VERSION004]" in log, log
    shutil.copyfile(work / "real_vgui2.dll", binary / "vgui2.dll")
    (binary / "engine.dll").rename(work / "real_engine.dll")
    run(expected="FAILED Load: engine.dll", calls=[])
    shutil.copyfile(work / "test_engine.dll", binary / "engine.dll")
    run(expected="FAILED Interface missing: engine.dll", env={"TEST_NO_ENGINE": "1"})
    shutil.copyfile(work / "test_engine.dll", binary / "vgui2.dll")
    run(expected="FAILED Interface missing")
    (binary / "vgui2.dll").rename(work / "vgui.dll")
    log = run(expected="FAILED Load")
    assert "] Disconnect " not in log and "] Shutdown " in log, log
    shutil.copyfile(work / "real_vgui2.dll", binary / "vgui2.dll")
    run(expected="FAILED Connect: VENGINE", env={"TEST_CONNECT_FAIL": "1"}, calls=[b"Connect"])
    run(expected="FAILED Init: VENGINE", env={"TEST_INIT_FAIL": "1"},
        calls=[b"Connect", b"SetStartupInfo", b"Init", b"Disconnect"])
    lifecycle = [b"Connect", b"SetStartupInfo", b"Init", b"Run", b"Shutdown", b"Disconnect"]
    shutil.copyfile(work / "real_engine.dll", binary / "real_engine.dll")
    with zipfile.ZipFile(root / "zip0.zip", "w") as archive:
        archive.writestr("resource/gameevents.res", """
            "gameevents" {
                "probe" { "eventid" "1" "reliable" "1" "number" "short" "flag" "bool" "text" "string" }
                "wide" { "eventid" "300" "local" "1" "number" "short" "flag" "bool" "text" "string" }
            }""")
        strings = b"\0compiled.vmt\0Compiled\0"
        archive.writestr("probe.vkv", struct.pack("<4s6I", b"VKVF", 1, 3, 0, 1, 14, len(strings)) + strings
                         + struct.pack("<IhhhBIhhh", 1, 2, 0, -1, 1, 1, 1, 0, 1))
        archive.writestr("packed.bin", b"abcdef")
        archive.writestr("empty.bin", b"")
        archive.writestr("scripts/game_sounds_manifest.txt", '"game_sounds_manifest" { "precache_file" "scripts/probe.txt" }')
        archive.writestr("scripts/probe.txt", '"Probe" { "wave" "vo/$gender/probe.wav" "delay_msec" "125" }')
        archive.writestr("scripts/global_actors.txt", '"actors" { "probe" "female" }')
        archive.writestr("maps/test_level_sounds.txt", '"Probe" { "wave" "override.wav" }')
        # SE2007 scene image with one string, one directory entry and a compressed binary VCD.
        scene = b"bvcd\x04" + bytes(8)
        raw = lzma.compress(scene, format=lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": 1 << 20}])
        data = struct.pack("<4sIIBI", b"LZMA", len(scene), len(raw), 93, 1 << 20) + raw
        header = struct.pack("<4s5I8s", b"VSIF", 2, 1, 1, 32, 24, b"Probe")
        entry = struct.pack("<4I", zlib.crc32(rb"scenes\probe.vcd"), 60, len(data), 48)
        archive.writestr("scenes/scenes.image", header + entry + struct.pack("<3I", 500, 1, 0) + data)
        for model, version in (("test37", 37), ("test44", 44), ("error", 44)):
            header = struct.pack("<4sii64si", b"IDST", version, 123, model.encode(), 512)
            archive.writestr(f"models/{model}.mdl", header.ljust(512, b"\0"))
        archive.writestr("models/test44.vvd", struct.pack("<4s4i36xii", b"IDSV", 4, 123, 1, 0, 64, 64))
    for flags in ([], ["-noasync"]):
        run("-game", "my mod", "+map", "test", "-vulkan", *flags, env={"TEST_FILESYSTEM": "1"}, calls=lifecycle)
    (root / "zip0.zip").unlink()

    mod = root / "my mod"
    mod.mkdir(exist_ok=True)
    (mod / "maplist.txt").write_text("test\n")
    (mod / "passes.txt").write_text(
        '"reslists" { "maplist" "maplist.txt" "basecommandline" "-makereslists -usereslistfile maplist.txt" '
        '"0" { "subdir" "first" } "1" { "subdir" "second" } }')
    for stage, extra in (("first", "z"), ("second", "a")):
        folder = mod / "reslists_work" / stage
        folder.mkdir(parents=True)
        (folder / "test.lst").write_text(f'"SOUND/shared.wav"\n"models/{extra}.mdl"\n')
    args = ("-game", "my mod", "+map", "test", "-vulkan", "-makereslists", "passes.txt")
    merged = mod / "reslists" / "test.lst"
    for flags, passes in (((), 2), (("-startstage", "1"), 1), (("-collate",), 0)):
        run(*args, *flags, calls=lifecycle * passes + lifecycle[:3] + lifecycle[4:])
        assert merged.read_text().splitlines() == [r'"models\a.mdl"', r'"models\z.mdl"', r'"sound\shared.wav"']
        merged.unlink()

    log = run("-basedir", "content root", "-game", "hl2", "-GAME", "my mod",
              "-game", "+map", "test", "-windowed", "-vulkan", "-vproject", "unrelated",
              env={"VProject": "other project"}, calls=lifecycle * 2)
    assert "Base=" + str(work / "content root") in log, log
    assert log.count("Engine returned restart") == 1 and log.count("Engine returned exit") == 1, log
    for module in ("vgui2.dll", "vguimatsurface.dll", "datacache.dll", "studiorender.dll", "vphysics.dll", "valve_avi.dll"):
        assert log.count("] Load " + module) == 2 and log.count("] Unload " + module) == 2, log
    assert log.count("] Shutdown VFileSystem017") == 2, log
    log = run("-game", "my mod", "+map", "test", "-vulkan")
    assert "Base=" + str(root) + " Bin=" + str(binary) in log, log
    run("-game", "my mod", "+map", "test", "-vulkan", "-noshaderapi", calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-dx12", "-windowed", calls=lifecycle * 2)
    run("-game", "my mod", "+map", "test", "-dx12", "-vulkan", calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-dx12", "-noshaderapi", calls=lifecycle)
    profile = binary / "dxsupport.cfg"
    settings = '"DefaultRes" "800" "ConVar.mat_picmip" "1" "ConVar.mat_specular" "0" "ConVar.mat_fullbright" "1"'
    profile.write_text(f'"dxsupport" {{ "high" {{ "name" "90" {settings} }} "low" {{ "name" "81" {settings} }} '
                       '"card" { "VendorID" "0x10de" "MinDeviceID" "0x0000" "MaxDeviceID" "0xffff" '
                       '"MaxDXLevel" "98" "DXLevel" "81" } }')
    run("-game", "my mod", "+map", "test", "-vulkan", "-low", env={"TEST_AUTOCONFIG": "1"}, calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-vulkan", "-high", "-dxlevel", "95", env={"TEST_AUTOCONFIG": "1"}, calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-dx12", env={"TEST_AUTOCONFIG": "1"}, calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-dx12", "-dxlevel", "95", env={"TEST_AUTOCONFIG": "1"}, calls=lifecycle)
    run("-game", "my mod", "+map", "test", "-backgroundtest", env={"TEST_DX9": "1", "TEST_AUTOCONFIG": "1"}, calls=lifecycle)
    profile.unlink()
    for level in (60, 70, 80, 81, 90):
        run("-game", "my mod", "+map", "test", "-maxdxlevel", str(level), env={"TEST_DX9": "1"}, calls=lifecycle)
    log = run("-game", "my mod", "+map", "test", "-vulkan", "-windowed", "-textmode",
              env={"TEST_INIT_RESTART": "1"}, calls=lifecycle[:3] + [b"Disconnect"] + lifecycle)
    assert log.count("Engine returned restart") == 1 and "Run VENGINE_LAUNCHER_API_VERSION004" in log, log
    log = run("-game", "my mod", "+map", "test", "-vulkan", "-windowed",
              env={"TEST_002": "1"}, calls=lifecycle * 2)
    assert log.count("Run VENGINE_LAUNCHER_API_VERSION002") == 2, log
    log = run("-game", "my mod", "+map", "test", "-vulkan", "-windowed",
              env={"TEST_LEGACY": "1"}, calls=[b"Legacy"] * 2)
    assert log.count("Run VENGINE_LAUNCHER_API_VERSION001") == 2, log

    # The bootstrap also runs directly from bin. Content stays one level up.
    shutil.copyfile(root / "hl2.exe", binary / "hl2.exe")
    log = run("-game", "my mod", "+map", "test", "-vulkan", exe=binary / "hl2.exe")
    assert "Base=" + str(root) + " Bin=" + str(binary) in log, log
    log = run("-basedir", "content root/.", "-game", "-game", "my mod", "+map", "test",
              "-vulkan", exe=binary / "hl2.exe", calls=lifecycle)
    assert "Base=" + str(work / "content root") + " Bin=" + str(binary) in log, log
    shutil.copyfile(root / "hl2.exe", root / "tf2.exe")
    log = run(exe=root / "tf2.exe", env={"TEST_NO_ENGINE": "1"}, expected="FAILED Interface missing")
    assert " Game=tf2" in log, log
    print("Launcher tests passed")
