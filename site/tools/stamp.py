"""Adds a version to every file address in a copy of the site, so that browsers
never combine saved files of an older version with new ones. Used by pages.yml.

    python3 site/tools/stamp.py <folder> <version>
"""
import re
import sys
from pathlib import Path

folder, version = Path(sys.argv[1]), sys.argv[2]
address = re.compile(r"""(["'(](?:\./)?(?:assets/[\w.-]+|main\.js|style\.css))(?=["')])""")
for name in ("index.html", "legal.html", "main.js", "style.css"):
    text, count = address.subn(r"\1?v=" + version, (folder / name).read_text())
    assert count, name
    (folder / name).write_text(text)
    print(name, count)
