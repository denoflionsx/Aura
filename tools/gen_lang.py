#!/usr/bin/env python3
"""The port's translatable text (port/include/pc_loc.h, docs/translations.md): every TRG("id", "...")
and TR("id", "...") (and TRGN, TRN) in port/ and game/ as lang/game.json and lang/ui.json, each an object
from the id to its English, sorted, for translators to copy into a mod's LANG/ and change. In game.json
the game's line end (a NUL in the source) is "\\u0000" and Shift-JIS bytes are decoded as cp932; in
ui.json an ImGui "##id" is left off. An id is lower case, "area.words", and has one English.
--check: fail when the files aren't current, an id has two Englishes, or a translation in
lang/<language>/ (built into the game) lacks a string, has an unused one or doesn't fit its English
(ctest lang_strings).
--pseudo MOD: a test translation mod with every string in brackets.
--compare MOD: the ids MOD's LANG/ lacks and the ones it has that the game no longer uses."""
import argparse, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = ["port", "game/src", "game/include"]
EXTENSIONS = (".cpp", ".h", ".inc", ".c")
CALL = re.compile(r'(?<![A-Za-z0-9_])(TRGN|TRG|TRN|TR)\(\s*"([^"\n]*)"\s*,\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+)\)')
ID = re.compile(r'[a-z0-9_]+\.[a-z0-9_.]+')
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
    game, ui, errors = {}, {}, []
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
                    sid = m.group(2)
                    raw = b"".join(unescape(body, where) for body in LITERAL.findall(m.group(3)))
                    if m.group(1) in ("TRG", "TRGN"):
                        table, english = game, raw.decode("cp932")
                    else:
                        table, english = ui, raw.decode("utf-8").split("##")[0]
                    if not ID.fullmatch(sid):
                        errors.append(f"{where}: \"{sid}\" isn't an id (lower case, area.words)")
                    elif sid in table and table[sid][0] != english:
                        errors.append(f"{where}: \"{sid}\" has other English at {table[sid][1]}")
                    else:
                        table.setdefault(sid, (english, where))
    if errors:
        sys.exit("\n".join(errors))
    return {k: v[0] for k, v in game.items()}, {k: v[0] for k, v in ui.items()}


# lang/<language>/, built into the game (CMakeLists.txt, port/ps2/loc_load.cpp)
LANGUAGES = ("french", "german", "italian", "spanish")
CONVERSION = re.compile(r"%[-+ #0-9.*hlLzjt]*(.)", re.S)


def shape(text):
    # (what port/loc/loc.cpp checks: %-codes in order, {n} places, line ends and breaks)
    return ([m.group(0) for m in CONVERSION.finditer(text)], sorted(re.findall(r"\{\d+\}", text)),
            [c for c in text if c in "\0\n"])


def check_languages(game, ui):
    errors = []
    for language in (*LANGUAGES, "japanese", "korean"):
        for name, strings in (("game.json", game), ("ui.json", ui)):
            if language not in LANGUAGES and name == "ui.json":
                continue
            where = f"lang/{language}/{name}"
            pairs = json.load(open(os.path.join(ROOT, "lang", language, name), encoding="utf-8"), object_pairs_hook=list)
            have = dict(pairs)
            if len(have) != len(pairs):
                errors.append(f"{where}: an id is in it twice")
            if language in LANGUAGES:
                errors += [f"{where}: not translated: {k}" for k in sorted(set(strings) - set(have))]
            errors += [f"{where}: no longer used: {k}" for k in sorted(set(have) - set(strings))]
            for k in sorted(set(have) & set(strings)):
                if shape(have[k]) != shape(strings[k]):
                    errors.append(f"{where}: {k}: not the English's %-codes, {{n}} places and line ends")
                if not have[k].strip():
                    errors.append(f"{where}: {k}: empty")
                for char in have[k]:
                    if ord(char) > 0xffff or 0xd800 <= ord(char) <= 0xdfff:
                        errors.append(f"{where}: {k}: {char!r} isn't in the bundled BMP font")
    return errors


def compare(mod, game, ui):
    lang = os.path.join(mod, "LANG")
    if not os.path.isdir(lang):
        lang = os.path.join(mod, "lang")
    if not os.path.isdir(lang):
        lang = mod
    for name, strings in (("game.json", game), ("ui.json", ui)):
        path = os.path.join(lang, name)
        have = json.load(open(path, encoding="utf-8")) if os.path.exists(path) else {}
        missing = sorted(set(strings) - set(have))
        unused = sorted(set(have) - set(strings))
        print(f"{path}: {len(have)} of {len(strings)}")
        for k in missing:
            print(f"  not translated: {k}: {json.dumps(strings[k], ensure_ascii=False)}")
        for k in unused:
            print(f"  no longer used: {k}")


def pseudo(text):
    # (each line in brackets; the line ends, %-codes and {n} places kept)
    end = len(text.rstrip("\0\n"))
    body, tail = text[:end], text[end:]
    return "\0".join("\n".join("[" + part + "]" if part.strip() else part for part in line.split("\n")) for line in body.split("\0")) + tail


def render(strings):
    return json.dumps({k: strings[k] for k in sorted(strings)}, ensure_ascii=False, indent=2) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="fail if lang/ isn't current")
    parser.add_argument("--pseudo", metavar="MOD", help="write a test translation mod to MOD: every string in [brackets], so untranslated text stands out")
    parser.add_argument("--compare", metavar="MOD", help="list the ids MOD's LANG/ lacks and the ones the game no longer uses")
    args = parser.parse_args()
    game, ui = collect()
    if args.compare:
        compare(args.compare, game, ui)
        return
    if args.pseudo:
        lang = os.path.join(args.pseudo, "LANG")
        os.makedirs(lang, exist_ok=True)
        for name, strings in (("game.json", game), ("ui.json", ui)):
            with open(os.path.join(lang, name), "w", encoding="utf-8", newline="\n") as f:
                json.dump({k: pseudo(strings[k]) for k in sorted(strings)}, f, ensure_ascii=False, indent=2)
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
    if args.check:
        errors = check_languages(game, ui)
        if errors:
            sys.exit("\n".join(errors))
    print(f"lang/game.json: {len(game)} strings, lang/ui.json: {len(ui)} strings")


if __name__ == "__main__":
    main()
