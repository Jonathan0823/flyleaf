#!/usr/bin/env python3
"""List the STR_* keys a translation is missing compared with english.yaml.

Uses the rules from gen_i18n.py: a key is missing when absent or blank, and
extra when English does not define it. Prints nothing for a complete language.

Usage:
    python3 scripts/check_translation_keys.py [language] [--dir DIR]

language is a stem (spanish), a file name (spanish.yaml) or a path. Without
one, every non-English translation is checked.
"""

import argparse
import sys
from pathlib import Path
from typing import List, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_i18n import find_extra_keys, find_missing_keys, parse_yaml_file

DEFAULT_DIR = Path(__file__).resolve().parents[1] / "lib/I18n/translations"


def find_english(directory: Path) -> Path:
    for path in sorted(directory.glob("*.yaml")):
        if parse_yaml_file(str(path)).get("_language_code", "").upper() == "EN":
            return path
    raise FileNotFoundError(f"No English (_language_code: EN) file in {directory}")


def resolve_language(directory: Path, name: str) -> Path:
    for candidate in (Path(name), directory / name, directory / f"{name}.yaml"):
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"Translation not found: {name}")


def check(english_path: Path, lang_path: Path) -> Tuple[List[str], List[str]]:
    english = parse_yaml_file(str(english_path))
    lang = parse_yaml_file(str(lang_path))
    return find_missing_keys(english, lang), find_extra_keys(english, lang)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="List missing and extra translation keys.")
    parser.add_argument("language", nargs="?", help="language stem, file name or path (default: all)")
    parser.add_argument("--dir", type=Path, default=DEFAULT_DIR, help="translations directory")
    args = parser.parse_args(argv)

    try:
        english_path = find_english(args.dir).resolve()
        if args.language:
            targets = [resolve_language(args.dir, args.language)]
        else:
            targets = sorted(args.dir.glob("*.yaml"))
        for path in targets:
            if path.resolve() == english_path:
                continue
            missing, extra = check(english_path, path)
            if not missing and not extra:
                continue
            print(f"{path.name}: {len(missing)} missing, {len(extra)} extra")
            for key in missing:
                print(f"  missing {key}")
            for key in extra:
                print(f"  extra   {key}")
    except (OSError, ValueError) as e:
        print(f"Error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
