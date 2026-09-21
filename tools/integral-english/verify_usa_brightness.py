"""Compatibility entry point: verify all regional brightness textures and a build.

Accepts verify_official_brightness.py's arguments. Without --game/--asi, retain
the old installed-game/build auto-detection, but no longer require stage dumps.
"""
import os
from pathlib import Path
import sys

from verify_official_brightness import main
from workdir import GAME


def default_asi():
    override = os.environ.get("INTEGRAL_ENGLISH_ASI")
    root = Path(__file__).resolve().parents[2]
    candidates = [Path(override)] if override is not None else [
        root / "x64" / "Release" / "MGSM2Fix.asi", root / "Release" / "MGSM2Fix.asi"]
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)
    raise SystemExit("Cannot find a built MGSM2Fix ASI; pass --asi or set INTEGRAL_ENGLISH_ASI.")


if __name__ == "__main__":
    for flag, value in (("--game", GAME), ("--asi", None)):
        if not any(arg == flag or arg.startswith(flag + "=") for arg in sys.argv[1:]):
            if flag == "--asi":
                value = default_asi()
            if not value:
                raise SystemExit("Cannot find the installed game; pass --game or set INTEGRAL_ENGLISH_GAME.")
            sys.argv.extend([flag, str(value)])
    main()
