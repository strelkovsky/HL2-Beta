#!/usr/bin/env python3
"""Generate the model PS 2.0b variants using the Windows SDK compiler."""
from pathlib import Path
import tempfile

from generate_volume_clouds import compile_shader, write_include


def main():
    with tempfile.TemporaryDirectory(prefix='model-phong-') as tmp:
        variants = []
        # Matches the index in DrawVertexLitAndUnlitGeneric_DX9.
        for index in range(16):
            defines = [f'/D{name}={(index >> bit) & 1}' for bit, name in
                       enumerate(('BUMPMAP', 'CUBEMAP', 'DETAILTEXTURE', 'SELFILLUM'))]
            variants.append(compile_shader('ps_2_b', 'phong_ps20b.fxc', defines, Path(tmp) / 'ps.h'))
        write_include('phong_ps20b', 'PRECOMPILED_PIXEL_SHADER', variants, 'generate_phong.py')


if __name__ == '__main__':
    main()
