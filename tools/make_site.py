#!/usr/bin/env python3
"""Puts the website together in build/site, ready to upload to any static host.

  python3 tools/make_site.py [--mod FILE] [--installer FILE] [--draft]

The feature list comes from core/Catalog.cpp and the version from mod.json, so
the page cannot disagree with the mod. --draft allows missing downloads.
"""
import argparse
import hashlib
import html
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "site"

# Catalogue prefix -> tab name, in the columns they are shown in.
COLUMNS = [
    [("general", "MetroHack"), ("speedhack", "Speedhack"), ("replay", "Replay"), ("screenshot", "Screenshot"),
     ("display", "Display"), ("interface", "Interface")],
    [("bypass", "Bypass"), ("creator", "Creator")],
    [("cosmetic", "Cosmetic")],
    [("level", "Level")],
    [("status", "Status"), ("safety", "Cheat Safety")],
    [("universal", "Universal"), ("utility", "Utility")],
]
STRING = r'"((?:[^"\\]|\\.)*)"'


def features():
    text = (ROOT / "core" / "Catalog.cpp").read_text(encoding="utf-8")
    text = text.split("return add(Kind::Action", 1)[1]
    entry = re.compile(
        r'\b(?:toggle|action|add)\(\s*(?:Kind::(\w+),\s*)?' + STRING + r',\s*' + STRING
        + r',\s*(Safe|Cheat),\s*((?:"(?:[^"\\]|\\.)*"\s*)+)')
    found = [
        dict(id=m[2], name=m[3], cheat=m[4] == "Cheat",
             text="".join(re.findall(STRING, m[5])).replace('\\"', '"'))
        for m in entry.finditer(text)
    ]
    expected = len(re.findall(r'\b(?:toggle|action)\(\s*"|\badd\(Kind::', text))
    if len(found) != expected:
        sys.exit(f"read {len(found)} of {expected} catalogue entries: fix the pattern in {__file__}")
    return found


def french(found):
    text = (ROOT / "core" / "French.cpp").read_text(encoding="utf-8")
    texts = {id: said.replace('\\"', '"') for id, said in re.findall(r'\{' + STRING + ', ' + STRING + r'\}', text)}
    if missing := [f["id"] for f in found if f["id"] not in texts]:
        sys.exit(f"core/French.cpp has nothing for {missing}")
    return [f | {"text": texts[f["id"]]} for f in found]


def menu(found):
    out, used = [], 0
    for column in COLUMNS:
        out.append('<div class="column">')
        for prefix, name in column:
            rows = sorted((f for f in found if f["id"].split(".")[0] == prefix), key=lambda f: f["name"].lower())
            used += len(rows)
            out.append(f'<details class="tab" open><summary>{name}</summary><ul>')
            for f in rows:
                out.append('<li><button type="button" aria-pressed="false" data-text="%s"%s>%s</button></li>' % (
                    html.escape(f["text"]), " data-cheat" if f["cheat"] else "", html.escape(name if f["name"] == "Enabled" else f["name"])))
            out.append("</ul></details>")
        out.append("</div>")
    if used != len(found):
        sys.exit("a catalogue prefix has no tab in COLUMNS")
    return "\n".join(out)


def main():
    args = argparse.ArgumentParser()
    args.add_argument("--mod", type=Path, default=ROOT / "build" / "metrohack.menu.geode")
    args.add_argument("--installer", type=Path, default=ROOT / "build" / "installer" / "MetroHack-Installer.exe")
    args.add_argument("--draft", action="store_true")
    args = args.parse_args()

    # Written over rather than replaced, so a preview server that has it open keeps working.
    OUT.mkdir(parents=True, exist_ok=True)
    shutil.copytree(ROOT / "site", OUT, dirs_exist_ok=True, ignore=shutil.ignore_patterns("address.txt"))
    (OUT / "download").mkdir(exist_ok=True)

    found = features()
    values = {
        "version": json.loads((ROOT / "mod.json").read_text(encoding="utf-8"))["version"].lstrip("v"),
        "count": str(len(found)),
        "address": (ROOT / "site" / "address.txt").read_text(encoding="utf-8").strip().rstrip("/"),
        "menu": menu(found),
        "menu_fr": menu(french(found)),
    }
    for key, path in (("mod", args.mod), ("installer", args.installer)):
        if path.exists():
            data = path.read_bytes()
            (OUT / "download" / path.name).write_bytes(data)
            values[key + "_size"] = f"{len(data) / 1e6:.1f} MB"
            if key == "mod":  # what the installer and the mod's own update check read
                newest = {"version": values["version"], "sha256": hashlib.sha256(data).hexdigest()}
                (OUT / "version.json").write_text(json.dumps(newest) + "\n", encoding="utf-8", newline="\n")
        elif args.draft:
            values[key + "_size"] = "not built yet"
        else:
            sys.exit(f"{path} is missing: build it first, or pass --draft")

    for page in (OUT / "index.html", OUT / "fr" / "index.html"):
        text = page.read_text(encoding="utf-8")
        for key, value in values.items():
            if page.parent != OUT and key.endswith("_size"):
                value = value.replace(".", ",").replace("MB", "Mo")
            text = text.replace("{{" + key + "}}", value)
        for name in ("style.css", "site.js", "lang.js"):  # so browsers never mix a new page with an old file
            mark = hashlib.sha256((OUT / name).read_bytes()).hexdigest()[:8]
            text = text.replace(f'{name}"', f'{name}?{mark}"')
        if left := re.findall(r"\{\{\w+\}\}", text):
            sys.exit(f"nothing to put in {left}")
        page.write_text(text, encoding="utf-8", newline="\n")
    print(f"{OUT}: {len(found)} features, version {values['version']}")


if __name__ == "__main__":
    main()
