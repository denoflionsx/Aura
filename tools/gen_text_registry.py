#!/usr/bin/env python3
"""Writes the text-table registries the asset tools read and patch (port/assets/text_native.cpp).

The game's text and data tables are in its source (game/src, game/include/source/*.inc). For every
source file defining tables, this writes game/include/source/<file>_registry.inc: each table's
name, address, size and type, the byte length of every string literal in it (multi-line strings
hold their lines NUL-separated, so a pointer alone doesn't tell where one ends), and the fields of
the struct types its tables use (offsetof, so the layout is the PC build's own). The source file
includes it at its end (under PC_PORT), so tables declared static are reached too.

Tables registered: arrays and objects of string pointers, of structs holding strings (directly or
in a nested struct), of pointers to such structs, and the data tables the port's tools need (sound
loads, cutscene streams; tools/text_tables_extra.txt names more). Run again after the game
sources change:

    python3 tools/gen_text_registry.py
"""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
game = root / 'game'
sources = sorted(list((game / 'src').rglob('*.cpp')) + list((game / 'src').rglob('*.CPP')))
headers = sorted((game / 'include').rglob('*.h'))
extra_names = set()
extra_file = root / 'tools' / 'text_tables_extra.txt'
if extra_file.exists():
    extra_names = {l.strip() for l in extra_file.read_text().splitlines() if l.strip() and not l.startswith('#')}
DATA_TYPES = {'SQ_LOAD', 'STREAMDATA', 'VOICE_DATA', 'FILEDATA', 'ccItemList', 'ccTradeList'}  # (tables the port's tools read and patch)


# ---- preprocessing: comments out, PC_PORT branches as the PC build sees them ----

def strip_comments(s):
    out = []
    i = 0
    n = len(s)
    while i < n:
        c = s[i]
        if c == '/' and i + 1 < n and s[i + 1] == '/':
            j = s.find('\n', i)
            i = n if j < 0 else j
        elif c == '/' and i + 1 < n and s[i + 1] == '*':
            j = s.find('*/', i + 2)
            out.append(' ' * 0)
            i = n if j < 0 else j + 2
        elif c in '"\'':
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == '\\' else 1
            out.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def preprocess(text):
    """Drops preprocessor lines, keeping what a PC build compiles (PC_PORT defined; other
    conditionals taken as false: debug options, #if 0)."""
    lines = strip_comments(text).split('\n')
    out = []
    stack = []  # (active now, taken some branch)

    def active():
        return all(a for a, _ in stack)
    for line in lines:
        s = line.strip()
        m = re.match(r'#\s*(\w+)\s*(.*)', s)
        if m:
            d, arg = m.group(1), m.group(2)
            if d in ('if', 'ifdef', 'ifndef'):
                if d == 'ifdef':
                    v = arg.strip() == 'PC_PORT'
                elif d == 'ifndef':
                    v = arg.strip() != 'PC_PORT'
                else:
                    v = bool(re.match(r'defined\s*\(?\s*PC_PORT\s*\)?\s*$', arg)) or arg.strip() == '1'
                    if re.match(r'!\s*defined\s*\(?\s*PC_PORT', arg):
                        v = False
                stack.append([v, v])
            elif d == 'elif':
                if stack:
                    stack[-1][0] = False if stack[-1][1] else False
            elif d == 'else':
                if stack:
                    stack[-1][0] = not stack[-1][1]
                    stack[-1][1] = True
            elif d == 'endif':
                if stack:
                    stack.pop()
            out.append('')
            continue
        out.append(line if active() else '')
    return '\n'.join(out)


# ---- constants for array sizes ----

consts = {}
for h in headers:
    for m in re.finditer(r'(?:inline\s+)?constexpr\s+(?:unsigned\s+)?int\s+(\w+)\s*=\s*([^;]+);', strip_comments(h.read_text(errors='replace'))):
        consts[m.group(1)] = m.group(2)


def evaluate(expr, depth=0):
    expr = expr.strip()
    if not expr:
        return None
    e = re.sub(r'imoq::', '', expr)
    e = re.sub(r'\b(\d+)[uUlL]+\b', r'\1', e)

    def sub(m):
        name = m.group(0)
        if name in consts and depth < 8:
            v = evaluate(consts[name], depth + 1)
            return str(v) if v is not None else name
        return name
    e = re.sub(r'\b[A-Za-z_]\w*\b', sub, e)
    if re.search(r'[A-Za-z_]', e.replace('0x', '').replace('0X', '')):
        return None
    try:
        return int(eval(e, {'__builtins__': {}}))
    except Exception:
        return None


# ---- struct types ----

PRIMS = {
    'char': 'b', 'signed char': 'b', 'unsigned char': 'B', 'u8': 'B', 's8': 'b',
    'short': 'h', 'signed short': 'h', 'unsigned short': 'H', 'short int': 'h', 's16': 'h', 'u16': 'H',
    'int': 'i', 'signed int': 'i', 'signed': 'i', 'unsigned int': 'I', 'unsigned': 'I', 's32': 'i', 'u32': 'I',
    'long': 'q', 'long long': 'q', 'unsigned long long': 'Q', 'slong': 'q', 'ulong': 'Q', 's64': 'q', 'u64': 'Q',
    'float': 'f', 'double': 'd', 'bool': 'B',
}


def clean_type(t):
    t = re.sub(r'\b(const|volatile|static|mutable|inline|class|struct)\b', ' ', t)
    return re.sub(r'\s+', ' ', t).strip()


class Field:
    def __init__(self, name, base, ptr, dims):
        self.name, self.base, self.ptr, self.dims = name, base, ptr, dims

    def count(self):
        c = 1
        for d in self.dims:
            c *= d
        return c


structs = {}  # name -> list of Field (None if unparseable)
bases = {}
all_code = {}
for p in headers + sources:
    all_code[p] = preprocess(p.read_text(errors='replace'))
for p, code in all_code.items():
    for m in re.finditer(r'\b(class|struct)\s+(\w+)\s*(?::\s*(?:public\s+)?(\w+)\s*)?\{', code):
        name = m.group(2)
        start = m.end()
        depth = 1
        i = start
        while i < len(code) and depth:
            depth += {'{': 1, '}': -1}.get(code[i], 0)
            i += 1
        body = code[start:i - 1]
        # members at this level only (nested braces dropped: methods' bodies, nested types)
        flat = []
        d = 0
        for ch in body:
            if ch == '{':
                d += 1
                flat.append(';' if d == 1 else '')
                continue
            if ch == '}':
                d -= 1
                continue
            if d == 0:
                flat.append(ch)
        fields = []
        ok = True
        for decl in ''.join(flat).split(';'):
            decl = re.sub(r'\b(public|private|protected)\s*:', '', decl).strip()
            if not decl or '(' in decl or decl.startswith(('typedef', 'using', 'friend', 'enum', 'static', 'template')) or '=' in decl and '[' not in decl and 'static' in decl:
                continue
            if decl.startswith('static') or 'operator' in decl:
                continue
            decl = re.sub(r'=\s*[^,]+$', '', decl).strip()  # default member initializers
            mm = re.match(r'(.+?)([\*\s]+)(\w+)\s*((?:\[[^\]]*\])*)$', decl)
            if not mm:
                continue
            base = clean_type(mm.group(1))
            ptr = mm.group(2).count('*')
            dims = []
            for dexpr in re.findall(r'\[([^\]]*)\]', mm.group(4)):
                v = evaluate(dexpr)
                if v is None:
                    ok = False
                dims.append(v if v is not None else 0)
            if ':' in mm.group(3):
                ok = False
            fields.append(Field(mm.group(3), base, ptr, dims))
        if name not in structs or (structs[name] is None and ok):
            structs[name] = fields if ok else None
            if m.group(3):
                bases[name] = m.group(3)
            struct_file = p


def struct_fields(name, seen=()):
    f = structs.get(name)
    if f is None or name in seen:
        return None
    if name in bases:
        b = struct_fields(bases[name], seen + (name,))
        if b is None:
            return None
        return b + f
    return f


def has_strings(name, seen=()):
    f = struct_fields(name)
    if not f or name in seen:
        return False
    for x in f:
        if x.base in ('char',) and x.ptr == 1:
            return True
        if x.ptr == 0 and x.base in structs and has_strings(x.base, seen + (name,)):
            return True
    return False


def kind_of(f):
    """A field's kind for the descriptor: s string pointer, c char buffer, p other pointer, t
    struct, a number code; None if not described."""
    if f.ptr == 1 and f.base in ('char', 'unsigned char', 'signed char'):
        return 's'
    if f.ptr:
        return 'p'
    if f.base == 'char' and f.dims:
        return 'c'
    if f.base in PRIMS:
        return PRIMS[f.base]
    if f.base in structs and struct_fields(f.base) is not None:
        return 't'
    return None


# ---- tables ----

decl_re = re.compile(r'^[ \t]*(static\s+)?(const\s+)?((?:unsigned\s+|signed\s+)?[A-Za-z_][\w:]*)\s*(\*?\s*(?:const\s*)?\*?\s*(?:const\s*)?)\s*(\w+)\s*((?:\[[^\]]*\])*)\s*=\s*', re.M)


def table_kind(base, ptr):
    base = clean_type(base)
    if ptr == 1 and base in ('char',):
        return 's'
    if ptr == 0 and base in structs and struct_fields(base) is not None and (has_strings(base) or base in DATA_TYPES):
        return 'T'
    if ptr >= 1 and base in structs and has_strings(base):
        return 'P'
    return None


def find_init_end(code, i):
    depth = 0
    n = len(code)
    while i < n:
        c = code[i]
        if c in '"\'':
            j = i + 1
            while j < n and code[j] != c:
                j += 2 if code[j] == '\\' else 1
            i = j + 1
            continue
        if c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
        elif c == ';' and depth == 0:
            return i
        i += 1
    return n


def tokens(init):
    out = []
    i = 0
    n = len(init)
    while i < n:
        c = init[i]
        if c.isspace():
            i += 1
        elif c in '{},':
            out.append(c)
            i += 1
        elif c == '"':
            lit = b''
            while i < n and init[i] == '"':
                j = i + 1
                while init[j] != '"':
                    j += 2 if init[j] == '\\' else 1
                lit += decode_literal(init[i + 1:j])
                i = j + 1
                while i < n and init[i].isspace():
                    i += 1
            out.append(('S', lit))
        else:
            j = i
            depth = 0
            while j < n and not (depth == 0 and init[j] in '{},'):
                if init[j] == '(':
                    depth += 1
                elif init[j] == ')':
                    depth -= 1
                elif init[j] == '"':
                    k = j + 1
                    while init[k] != '"':
                        k += 2 if init[k] == '\\' else 1
                    j = k
                j += 1
            out.append(('V', init[i:j].strip()))
            i = j
    return out


def decode_literal(s):
    out = bytearray()
    i = 0
    while i < len(s):
        c = s[i]
        if c != '\\':
            out += c.encode('latin-1')
            i += 1
            continue
        e = s[i + 1]
        if e == 'x':
            j = i + 2
            while j < len(s) and s[j] in '0123456789abcdefABCDEF':
                j += 1
            out.append(int(s[i + 2:j], 16) & 0xFF)
            i = j
        elif e in '01234567':
            j = i + 1
            while j < len(s) and j < i + 4 and s[j] in '01234567':
                j += 1
            out.append(int(s[i + 1:j], 8) & 0xFF)
            i = j
        else:
            out.append({'n': 10, 't': 9, 'r': 13, '0': 0, 'a': 7, 'b': 8, 'f': 12, 'v': 11}.get(e, ord(e)))
            i += 2
    return bytes(out)


class Walker:
    """Walks an initializer as the compiler places its values, giving each string-pointer slot of
    the table (in memory order) its literal's length (with its terminating NUL), or -1."""

    def __init__(self, toks):
        self.t = toks
        self.i = 0
        self.lengths = []

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else '}'

    def take(self):
        v = self.peek()
        self.i += 1
        return v

    def slots(self, base, ptr, dims):
        """The string slots of a value of this type."""
        n = 1
        for d in dims:
            n *= d
        if ptr == 1 and base == 'char':
            return n
        if ptr or base not in structs:
            return 0
        f = struct_fields(base) or []
        return n * sum(self.slots(x.base, x.ptr, x.dims) for x in f)

    def pad(self, count):
        self.lengths += [-1] * count

    def value(self, base, ptr, dims):
        """One value (braced or, when elided, taken from the running list)."""
        if dims:
            inner = dims[1:]
            count = dims[0]
            if base == 'char' and ptr == 0 and len(dims) == 1:
                self.skip_value()  # (a char buffer: no string slots)
                return
            braced = self.peek() == '{'
            if braced:
                self.take()
            k = 0
            while k < count and self.peek() != '}':
                self.value(base, ptr, inner)
                k += 1
                if self.peek() == ',':
                    self.take()
            if count - k > 0:
                self.pad((count - k) * self.slots(base, ptr, inner))
            if braced:
                while self.peek() != '}':
                    self.take()
                self.take()
            return
        if ptr == 1 and base == 'char':
            tk = self.take()
            if isinstance(tk, tuple) and tk[0] == 'S':
                self.lengths.append(len(tk[1]) + 1)
            else:
                self.lengths.append(-1)
                if tk == '{':  # ({ 0 })
                    while self.take() != '}':
                        pass
            return
        if ptr or base not in structs:
            self.skip_value()
            return
        f = struct_fields(base) or []
        braced = self.peek() == '{'
        if braced:
            self.take()
        k = 0
        while k < len(f) and self.peek() != '}':
            x = f[k]
            self.value(x.base, x.ptr, x.dims)
            k += 1
            if self.peek() == ',':
                self.take()
            if not braced and k < len(f) and self.peek() == '}':
                break
        for x in f[k:]:
            self.pad(self.slots(x.base, x.ptr, x.dims))
        if braced:
            while self.peek() != '}':
                self.take()
            self.take()

    def skip_value(self):
        tk = self.take()
        if tk == '{':
            depth = 1
            while depth:
                t = self.take()
                if t == '{':
                    depth += 1
                elif t == '}':
                    depth -= 1


tables_by_file = {}
problems = []
for src in sources:
    code = all_code[src]
    # The .inc files it includes (the decomp's generated text and tables)
    texts = [(src, code)]
    for inc in re.findall(r'#include "source/([A-Za-z0-9_]+)\.inc"', src.read_text(errors='replace')):
        if inc.endswith('_registry'):
            continue
        ip = game / 'include' / 'source' / f'{inc}.inc'
        if ip.exists():
            texts.append((ip, preprocess(ip.read_text(errors='replace'))))
    found = []
    for path, text in texts:
        # file scope only: blank out function bodies (a brace block after a ')')
        scope = list(text)
        stack = []  # per open brace: 'n' namespace/extern (transparent), 'f' function body, 'o' other
        i = 0
        while i < len(text):
            c = text[i]
            if c in '"\'':
                j = i + 1
                while j < len(text) and text[j] != c:
                    j += 2 if text[j] == '\\' else 1
                i = j + 1
                continue
            in_func = 'f' in stack
            if c == '{':
                k = i - 1
                while k >= 0 and text[k].isspace():
                    k -= 1
                head = text[max(0, k - 80):k + 1]
                if re.search(r'(namespace(\s+\w+)?|extern\s+"C")\s*$', head):
                    stack.append('n')
                elif not in_func and k >= 0 and (text[k] == ')' or re.search(r'\)\s*(const|noexcept|override)\s*$', head)):
                    stack.append('f')
                else:
                    stack.append('o')
            elif c == '}':
                if stack:
                    stack.pop()
            if in_func or (c == '{' and stack and stack[-1] == 'f'):
                scope[i] = ' ' if c != '\n' else '\n'
            i += 1
        scoped = ''.join(scope)
        for m in decl_re.finditer(scoped):
            base = clean_type(m.group(3))
            ptr = m.group(4).count('*')
            name = m.group(5)
            if base in ('return', 'case', 'else', 'delete', 'new', 'goto'):
                continue
            kind = table_kind(base, ptr)
            if kind is None and name in extra_names and ptr == 0 and base in structs and struct_fields(base) is not None:
                kind = 'T'  # (a struct table named in the extras list)
            if kind is None and name not in extra_names:
                continue
            dims_text = re.findall(r'\[([^\]]*)\]', m.group(6))
            end = find_init_end(scoped, m.end())
            init = scoped[m.end():end]
            lengths = None
            if kind in ('s', 'T'):
                dims = []
                known = True
                for k, dt in enumerate(dims_text):
                    if dt.strip() == '':
                        dims.append(None)
                    else:
                        v = evaluate(dt)
                        if v is None:
                            known = False
                        dims.append(v)
                if known:
                    toks = tokens(init)
                    if dims and dims[0] is None:
                        # unsized: as many as the braces hold
                        cnt = 0
                        d = 0
                        for t in toks[1:]:
                            if t == '{':
                                d += 1
                                if d == 1:
                                    cnt += 1 if kind == 'T' or len(dims) > 1 else 0
                            elif t == '}':
                                d -= 1
                            elif d == 0 and isinstance(t, tuple) and kind == 's' and len(dims) == 1:
                                cnt += 1
                        dims[0] = cnt
                    try:
                        w = Walker(toks)
                        w.value(base if kind == 'T' else 'char', 0 if kind == 'T' else 1, dims)
                        lengths = w.lengths
                    except Exception as e:
                        problems.append(f'{src.stem}/{name}: {e}')
                        lengths = None
            found.append((name, base, ptr, len(dims_text), kind, lengths))
    if found:
        tables_by_file[src] = found


# ---- writing ----

def descriptor_lines(tname, done, out):
    if tname in done:
        return
    done.add(tname)
    f = struct_fields(tname)
    rows = []
    for x in f:
        k = kind_of(x)
        if k is None:
            continue
        if k == 't':
            descriptor_lines(x.base, done, out)
        sub = f'"{x.base}"' if k in ('t', 'p') else '0'
        cnt = x.count() if k != 'c' else x.count()
        rows.append(f'    {{ "{x.name}", (unsigned long)offsetof({tname}, {x.name}), \'{k}\', {cnt}, {sub} }},')
    ident = re.sub(r'\W', '_', tname)
    out.append(f'static const PcTextField pcTextFields_{ident}[] = {{')
    out += rows if rows else ['    { 0, 0, 0, 0, 0 },']
    out.append('};')
    out.append(f'static PcTextTypeRegistrar pcTextType_{ident}("{tname}", sizeof({tname}), pcTextFields_{ident}, {len(rows)});')
    out.append('')


written = set()
total = 0
for src, found in tables_by_file.items():
    tag = src.stem
    unit = tag
    lines = ['// Generated by tools/gen_text_registry.py: this file\'s text and data tables, for the asset tools',
             '// (port/assets/text_native.cpp). Do not edit.', '', '#include <stddef.h>', '']
    done = set()
    for name, base, ptr, ndims, kind, lengths in found:
        if kind in ('T', 'P'):
            descriptor_lines(base, done, lines)
    for name, base, ptr, ndims, kind, lengths in found:
        if lengths:
            lines.append(f'static const short pcTextLengths_{name}[] = {{ {", ".join(str(min(v, 32767)) for v in lengths)} }};')
    lines.append(f'static const PcTextTable pcTextTables_{tag}[] = {{')
    for name, base, ptr, ndims, kind, lengths in found:
        if kind == 'T':
            t = f'"T:{base}"'
        elif kind == 'P':
            t = f'"P:{base}"'
        elif kind == 's':
            t = '"s"'
        else:
            t = f'"{PRIMS.get(base, "?")}"' if ptr == 0 else '"p"'
        row = f'sizeof({name}[0])' if ndims >= 2 else '0'
        lens = (f'pcTextLengths_{name}', str(len(lengths))) if lengths else ('0', '0')
        lines.append(f'    {{ "{name}", (void*)&{name}, sizeof({name}), {t}, {row}, {lens[0]}, {lens[1]} }},')
        total += 1
    lines += ['};', f'static PcTextRegistrar pcTextRegistrar_{tag}("{unit}", pcTextTables_{tag}, {len(found)});', '']
    (game / 'include' / 'source' / f'{tag}_registry.inc').write_text('\n'.join(lines))
    written.add(f'{tag}_registry.inc')
    code = src.read_text(errors='replace')
    include = f'#include "source/{tag}_registry.inc"'
    if include not in code:
        src.write_text(code.rstrip('\n') + f'\n\n#ifdef PC_PORT\n#include "pc_text.h"\n{include} // (the asset tools\' text and tables)\n#endif\n')
stale = [p for p in sorted((game / 'include' / 'source').glob('*_registry.inc')) if p.name not in written and 'voice_registry' not in p.name]
for p in stale:
    p.write_text('// Generated by tools/gen_text_registry.py: no tables here any more. Do not edit.\n')
print(f'{total} tables in {len(tables_by_file)} files; {len(stale)} registries emptied')
for p in problems[:30]:
    print('  problem:', p)
