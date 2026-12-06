#!/usr/bin/env python3
"""Create a separate retail trainstation map with a solid-start IK obstacle.

Copy the output into an isolated game's hl2/maps/d1_trainstation_01.bsp.
Start that game with -skip_gman_intro +r_mdl44_ik_recovery_debug 1.
Set +r_mdl44_ik_recovery 0 to observe the old behavior. Use --close-view
and +default_fov 50 for a closer view of the passenger's feet. Never use
the output as the primary game map; it is deliberately not the retail map.
"""

import argparse
import hashlib
import re
from pathlib import Path
import struct

RETAIL_SHA256 = "60b94d64311a51b23a7e19e21ae7cbbb4c7a6dbee0504b7e7a6116497a28b051"
OBSTACLE = b"""
{
"classname" "func_brush"
"targetname" "codex_ik_obstacle"
"origin" "-5311 -1893 36"
"angles" "0 0 0"
"parentname" "intro_train_2"
"model" "*144"
"Solidity" "0"
"StartDisabled" "0"
"rendermode" "0"
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail_map", type=Path, help="Unmodified retail d1_trainstation_01.bsp")
    parser.add_argument("output", type=Path, help="New output file in a test directory")
    parser.add_argument("--close-view", action="store_true", help="Move the initial camera closer to the passenger")
    args = parser.parse_args()
    if args.retail_map.resolve() == args.output.resolve():
        parser.error("output must be separate from the source")
    source = args.retail_map.read_bytes()
    if hashlib.sha256(source).hexdigest() != RETAIL_SHA256:
        parser.error("unexpected map hash; brush model and coordinates are specific to this retail map")
    if source[:4] != b"VBSP" or struct.unpack_from("<I", source, 4)[0] != 19:
        parser.error("expected BSP version 19")
    offset, length = struct.unpack_from("<II", source, 8)
    if offset + length > len(source) or not source[offset:offset + length].endswith(b"\0"):
        parser.error("invalid entity lump")
    entities = source[offset:offset + length].rstrip(b"\0")
    if args.close_view:
        pattern = rb'\{[^{}]*"targetname" "point_teleport_destination"[^{}]*\}'
        matches = list(re.finditer(pattern, entities))
        if len(matches) != 1:
            parser.error("expected one train-ride teleport")
        match = matches[0]
        block = match.group()
        origin, angles = b'"origin" "-9419 -2483 22"', b'"angles" "0 15 0"'
        if block.count(origin) != 1 or block.count(angles) != 1:
            parser.error("unexpected train-ride camera coordinates")
        block = block.replace(origin, b'"origin" "-9319 -2456 22"')
        block = block.replace(angles, b'"angles" "16 15 0"')
        entities = entities[:match.start()] + block + entities[match.end():]
    entities += OBSTACLE + b"\0"
    result = bytearray(source)
    while len(result) % 4:
        result.append(0)
    new_offset = len(result)
    result.extend(entities)
    struct.pack_into("<II", result, 8, new_offset, len(entities))
    # Refuse to overwrite any existing map, including the primary game copy.
    with args.output.open("xb") as output:
        output.write(result)
    print(f"Created test-only map: {args.output}")


if __name__ == "__main__":
    main()
