"""Install the retail boxcar choreography and its Russian voice lines.

Requires sourcepp and a locally owned Orange Box installation. Existing files
that differ are copied to the requested backup directory before replacement.
"""
import argparse
from hashlib import sha256
from pathlib import Path
from sourcepp import vpkpp

SCENES = ('boxcar_becareful', 'boxcar_go_nag01', 'boxcar_go_nag02',
          'boxcar_go_nag03', 'boxcar_go_nag04', 'boxcar_lethimhelp',
          'boxcar_scene', 'boxcar_scene_jolt', 'boxcar_vortstop')
# In this Russian depot the recording in each file belongs to the NEXT
# event, from boxcar_becareful through boxcar_vortstop. Other depots may
# already be correctly named. Only remap the verified set.
SHIFTED_JOLT_SHA256 = 'c275c98d7e4df5302dbd3de58c77fa82119ba2d95453a7cdfe79b24e27e474c9'
VOICES = ('boxcar_becareful', 'boxcar_becareful_b', 'boxcar_becareful_c',
          'boxcar_go_nag01', 'boxcar_go_nag02', 'boxcar_go_nag03',
          'boxcar_go_nag04', 'boxcar_jolt', 'boxcar_lethimhelp',
          'boxcar_lookout', 'boxcar_lookout_b', 'boxcar_lookout_d',
          'boxcar_sirens', 'boxcar_sirens_b', 'boxcar_sirens_c',
          'boxcar_vortstop')


def open_gcf(path):
    archive = vpkpp.GCF.open(str(path))
    if archive is None:
        raise RuntimeError(f'Cannot open archive: {path}')
    return archive


def read(archive, name):
    data = archive.read_entry('hl2/' + name)
    if not data:
        raise RuntimeError(f'Missing {name}')
    return data


def install(files, output, backup):
    for relative, data in files.items():
        dest = output / relative
        if dest.exists():
            old = dest.read_bytes()
            if old == data:
                continue
            previous = backup / relative
            previous.parent.mkdir(parents=True, exist_ok=True)
            if not previous.exists():
                previous.write_bytes(old)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        print(f'Installed {dest}')


def russian_voices(archive):
    sources = {name: f'canals/{name}' for name in (*VOICES, 'vort_reckoning')}
    shifted = sha256(read(archive, 'sound/vo/canals/boxcar_go_nag04.wav')).hexdigest() == SHIFTED_JOLT_SHA256
    if shifted:
        for dest, src in zip(VOICES[1:], VOICES):
            sources[dest] = f'canals/{src}'
        # The opening warning is missing here. Use "Careful, Freeman!"
        # by the same Russian citizen voice, which fits the one-second cue.
        sources['boxcar_becareful'] = 'npc/male01/lookoutfm01'
    sources['boxcar_startle01'] = 'npc/male01/' + ('squad_train04' if shifted else 'startle01')
    sources['boxcar_goodgod'] = 'npc/male01/' + ('gethellout' if shifted else 'goodgod')
    voices = {f'sound/vo/canals/{dest}.wav': read(archive, f'sound/vo/{src}.wav')
              for dest, src in sources.items()}
    mystery = 'sound/vo/npc/vortigaunt/mystery.wav'
    voices[mystery] = read(archive, mystery)
    return voices


def choreography(archive, output):
    scenes = [f'scenes/canals/{name}.vcd' for name in SCENES]
    scenes.append('scenes/npc/vortigaunt/mystery.vcd')
    files = {path: read(archive, path) for path in scenes}

    # Keep the two male citizen cues local to this scene. The old global
    # entries use English NPC sounds and are shared by other speakers.
    intro = 'scenes/canals/boxcar_scene.vcd'
    for cue in (b'startle01', b'goodgod'):
        files[intro] = files[intro].replace(b'npc_citizen.' + cue, b'canals.boxcar_' + cue)

    # The Russian lookout_d take lasts 2.36 s. The map starts the next
    # scene one second after this marker, on the same voice channel.
    # Allow the citizen to finish before the line introducing the charge.
    files[intro] = files[intro].replace(b'time 18.233334 -1.000000',
                                        b'time 19.033334 -1.000000', 1)

    script = 'scripts/game_sounds_canals_retail_missing.txt'
    path = output / script
    sounds = path.read_bytes() if path.exists() else b''
    events = {'canals.boxcar_startle01': 'canals/boxcar_startle01',
              'canals.boxcar_goodgod': 'canals/boxcar_goodgod',
              'npc_vortigaunt.mystery': 'npc/vortigaunt/mystery'}
    for event, wave in events.items():
        if f'"{event}"'.encode() not in sounds.lower():
            sounds += f"""
"{event}"
{{
    "channel"     "CHAN_VOICE"
    "volume"      "0.550"
    "pitch"       "PITCH_NORM"
    "soundlevel"  "SNDLVL_NORM"
    "wave"        "*vo/{wave}.wav"
}}
""".replace('\\n', '\\r\\n').encode()
    files[script] = sounds
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('backup', type=Path)
    parser.add_argument('--voice-overlay', type=Path,
                        help='Also update the higher-priority hl2_russian sound directory')
    args = parser.parse_args()
    steamapps = args.installation / 'steamapps'
    files = choreography(open_gcf(steamapps / 'half-life 2 content.gcf'), args.output)
    voices = russian_voices(open_gcf(steamapps / 'half-life 2_russian.gcf'))
    install({**files, **voices}, args.output, args.backup)
    if args.voice_overlay:
        install(voices, args.voice_overlay, args.backup / 'hl2_russian')


if __name__ == '__main__':
    main()
