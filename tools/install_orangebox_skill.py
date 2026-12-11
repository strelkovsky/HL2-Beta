"""Install the tracked Orange Box skill values into available game directories."""
from __future__ import annotations

import argparse
import shutil
from pathlib import Path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-root", type=Path, default=Path(__file__).resolve().parent.parent / "build")
    root = parser.parse_args().build_root.resolve()
    source = Path(__file__).with_name("skill_orangebox.cfg")
    targets = [root / name for name in ("hl2", "episode_compat", "episodic", "ep2") if (root / name).is_dir()]
    if not targets:
        raise SystemExit(f"No game directories found under {root}")
    for target in targets:
        cfg = target / "cfg"
        cfg.mkdir(parents=True, exist_ok=True)
        destination = cfg / source.name
        shutil.copyfile(source, destination)
        print(destination)


if __name__ == "__main__":
    main()
