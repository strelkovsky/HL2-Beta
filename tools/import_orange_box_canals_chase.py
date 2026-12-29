"""Install the Orange Box canal chase choreography using the retail sound aliases."""
import argparse
from pathlib import Path

from import_orange_box_boxcar import install, open_gcf, read


SCENES = ('massacre_scene00', 'massacre_scene01b', 'massacre_scene01c',
          'massacre_scene01d', 'massacre_scene02', 'massacre_scene_die01',
          'matt_01', 'matt_02', 'matt_03', 'matt_survived', 'matt_goodluck',
          'matt_go_nag01', 'matt_go_nag02', 'matt_go_nag03', 'matt_go_nag04',
          'matt_go_nag05')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('installation', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('backup', type=Path)
    args = parser.parse_args()
    archive = open_gcf(args.installation / 'steamapps/half-life 2 content.gcf')
    files = {}
    for scene in SCENES:
        path = f'scenes/canals/{scene}.vcd'
        data = read(archive, path)
        if scene == 'massacre_scene02':
            # These cues need gender-specific localized VO from the canals bank.
            for cue in (b'help01', b'overhere01'):
                data = data.replace(b'npc_citizen.' + cue, b'canals.massacre_' + cue)
        files[path] = data
    install(files, args.output, args.backup)


if __name__ == '__main__':
    main()
