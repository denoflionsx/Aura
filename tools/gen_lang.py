#!/usr/bin/env python3
"""The port's translatable text (port/include/pc_loc.h, docs/translations.md): every TRG("...") and
TR("...") (and TRGN, TRN) in port/ and game/ as lang/game.json and lang/ui.json, each an object from the English to
itself, sorted, for translators to copy into a mod's LANG/ and change. In game.json the game's line end (a NUL
in the source) is "\\u0000" and Shift-JIS bytes are decoded as cp932; in ui.json an
ImGui "##id" is left off. --check: fail when the files aren't current (ctest lang_strings).
--pseudo MOD: a test translation mod with every string in brackets."""
import argparse, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = ["port", "game/src", "game/include"]
EXTENSIONS = (".cpp", ".h", ".inc", ".c")
CALL = re.compile(r'(?<![A-Za-z0-9_])(TRGN|TRG|TRN|TR)\(\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+)\)')
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
SIMPLE = {"n": 10, "t": 9, "r": 13, "0": 0, "\\": 92, '"': 34, "'": 39, "a": 7, "b": 8, "f": 12, "v": 11, "?": 63}


def unescape(body, where):
    out = bytearray()
    i = 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("utf-8")
            i += 1
            continue
        e = body[i + 1]
        if e == "x":
            j = i + 2
            while j < len(body) and body[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(body[i + 2:j], 16) & 0xFF)
            i = j
        elif e in "01234567":
            j = i + 1
            while j < len(body) and j < i + 4 and body[j] in "01234567":
                j += 1
            out.append(int(body[i + 1:j], 8) & 0xFF)
            i = j
        elif e in SIMPLE:
            out.append(SIMPLE[e])
            i += 2
        else:
            raise SystemExit(f"{where}: an escape gen_lang.py doesn't know: \\{e}")
    return bytes(out)


def strip_comments(text):
    # (comments out, strings and line numbers kept)
    out, i, n = [], 0, len(text)
    while i < n:
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif text[i] in "\"'":
            q = text[i]
            j = i + 1
            while j < n and text[j] != q and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def collect():
    game, ui = {}, {}
    for top in SOURCES:
        for folder, _, files in os.walk(os.path.join(ROOT, top)):
            for name in sorted(files):
                if not name.endswith(EXTENSIONS) or name == "pc_loc.h":
                    continue
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="surrogateescape") as f:
                    text = strip_comments(f.read())
                for m in CALL.finditer(text):
                    where = f"{os.path.relpath(path, ROOT)}:{text.count(chr(10), 0, m.start()) + 1}"
                    raw = b"".join(unescape(body, where) for body in LITERAL.findall(m.group(2)))
                    if m.group(1) in ("TRG", "TRGN"):
                        key = raw.decode("cp932")
                        game.setdefault(key, where)
                    else:
                        key = raw.decode("utf-8").split("##")[0]
                        if key:
                            ui.setdefault(key, where)
    return game, ui


def pseudo(text):
    # (each line in brackets; the line ends, %-codes and {n} places kept)
    end = len(text.rstrip("\0\n"))
    body, tail = text[:end], text[end:]
    return "\0".join("\n".join("[" + part + "]" if part.strip() else part for part in line.split("\n")) for line in body.split("\0")) + tail


def render(strings):
    return json.dumps({k: k for k in sorted(strings)}, ensure_ascii=False, indent=2) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="fail if lang/ isn't current")
    parser.add_argument("--pseudo", metavar="MOD", help="write a test translation mod to MOD: every string in [brackets], so untranslated text stands out")
    args = parser.parse_args()
    game, ui = collect()
    if args.pseudo:
        lang = os.path.join(args.pseudo, "LANG")
        os.makedirs(lang, exist_ok=True)
        for name, strings in (("game.json", game), ("ui.json", ui)):
            with open(os.path.join(lang, name), "w", encoding="utf-8", newline="\n") as f:
                json.dump({k: pseudo(k) for k in sorted(strings)}, f, ensure_ascii=False, indent=2)
        print(f"{lang}: {len(game)} game strings, {len(ui)} window strings")
        return
    stale = []
    for name, strings in (("game.json", game), ("ui.json", ui)):
        path = os.path.join(ROOT, "lang", name)
        text = render(strings)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old == text:
            continue
        if args.check:
            stale.append(name)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    if stale:
        sys.exit("lang/" + ", lang/".join(stale) + " not current: run python3 tools/gen_lang.py")
    print(f"lang/game.json: {len(game)} strings, lang/ui.json: {len(ui)} strings")


if __name__ == "__main__":
    main()
