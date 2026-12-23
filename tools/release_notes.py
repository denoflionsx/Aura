#!/usr/bin/env python3
"""The text of a GitHub release: what to download, and the newest day of docs/changelog.md.

    python3 tools/release_notes.py dist/release-VERSION > notes.md
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LABELS = {
    "windows-x64": "Windows",
    "windows-arm64": "Windows on ARM",
    "linux-x64": "Linux",
    "linux-arm64": "Linux on ARM",
    "android-arm64": "Android",
}


def newest(changelog):
    """The newest day's heading and lines."""
    days = re.split(r"^## ", changelog, flags=re.M)[1:]
    if not days:
        raise SystemExit("docs/changelog.md has no days")
    day, _, lines = days[0].partition("\n")
    return day.strip(), lines.strip()


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    folder = Path(sys.argv[1])
    game = json.loads((folder / "update.json").read_text(encoding="utf-8"))
    server = json.loads((folder / "server-update.json").read_text(encoding="utf-8"))
    day, lines = newest((ROOT / "docs/changelog.md").read_text(encoding="utf-8"))
    print("Aura needs your own disc images of the four games. They are not included.\n")
    print("| System | Game | Server only |\n| --- | --- | --- |")
    for key, label in LABELS.items():
        if key in game:
            print(f"| {label} | `{game[key]['url']}` | {'`' + server[key]['url'] + '`' if key in server else ''} |")
    print("\nThe game and the server must be the same version to play online.")
    print(f"\n## Changes, {day}\n\n{lines}\n\nBuilt from {game['commit']}.")


if __name__ == "__main__":
    main()
