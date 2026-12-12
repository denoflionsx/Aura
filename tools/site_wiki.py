"""The modding wiki (site/wiki/*.md) as HTML pages, for tools/site_build.py.

Pages are Markdown, a small subset with no dependencies: # headings (the first # is the
page's title), paragraphs, - and 1. lists (nested by indentation), tables, fenced code,
> notes, `code`, **bold**, *italic*, [text](url) and wiki links [[Page]], [[Page|text]],
[[Page#heading|text]]. A page's name is its file's (Lua_API.md is "Lua API", wiki/Lua_API.html);
index.md is the main page. sidebar.md is the navigation on every page.
"""
import html
import os
import re

TEMPLATE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title} · Aura modding wiki</title>
<meta name="description" content="{summary}">
<link rel="icon" href="../favicon.svg" type="image/svg+xml">
<link rel="stylesheet" href="wiki.css">
</head>
<body>
<a class="skip" href="#article">Skip to the article</a>
<div class="wallpaper" aria-hidden="true"></div>
<header class="top">
  <a class="mark" href="../" title="The Aura site"><svg viewBox="0 0 48 48" aria-hidden="true"><use href="#shutter"/></svg><b>AURA</b></a>
  <span class="addr">aura://wiki/{slug}</span>
  <a class="top-link" href="index.html">Wiki</a>
  <a class="top-link play" href="../play/">Play</a>
</header>
<div class="layout">
<nav class="side" aria-label="Wiki">
{sidebar}
</nav>
<main id="article" class="window">
  <div class="titlebar"><span class="tb-check" aria-hidden="true">✓</span><span class="tb-name">{title}</span><span class="crumbs">{crumbs}</span></div>
  <article class="page">
    <h1>{title}</h1>
    {toc}
    {body}
  </article>
  <footer class="foot">Part of the <a href="index.html">Aura modding wiki</a>. Aura is an unofficial fan project, not
  affiliated with the games' makers; it distributes no game data.</footer>
</main>
</div>
<svg width="0" height="0" style="position:absolute" aria-hidden="true">
  <symbol id="shutter" viewBox="0 0 48 48"><g fill="currentColor">{shutter}</g></symbol>
</svg>
</body>
</html>
"""
SHUTTER = "".join(f'<path d="M24 4.5 L33.2 20.4 L15.4 20.4 Z" transform="rotate({8 + 60 * k} 24 24)"/>' for k in range(6))


def slugify(text):
    text = re.sub(r"<[^>]+>", "", text).lower()
    text = re.sub(r"[^\w\- ]", "", text)
    return re.sub(r"\s", "-", text.strip())


def page_file(name):
    return "index.html" if name in ("index", "Main page", "Main_page") else name.replace(" ", "_") + ".html"


class Wiki:
    def __init__(self, pages):
        self.pages = pages  # file stem -> title
        self.missing = []

    # ---- inline ----
    def inline(self, text):
        # code spans become placeholders first, so nothing inside them is touched and they can sit
        # inside bold text or a link's label
        codes = []

        def code(m):
            body = m.group(2).strip() if len(m.group(1)) > 1 else m.group(2)
            codes.append("<code>" + html.escape(body) + "</code>")
            return f"\x01{len(codes) - 1}\x01"

        text = re.sub(r"(`+)(.+?)\1", code, text)
        text = self.inline_plain(text)
        return re.sub(r"\x01(\d+)\x01", lambda m: codes[int(m.group(1))], text)

    def inline_plain(self, text):
        links = []

        def keep(s):
            links.append(s)
            return f"\x00{len(links) - 1}\x00"

        def wiki(m):
            target, _, label = m.group(1).partition("|")
            page, _, anchor = target.partition("#")
            stem = page.strip().replace(" ", "_")
            if stem and stem not in self.pages and stem != "index":
                self.missing.append(stem)
            href = (page_file(stem) if stem else "") + ("#" + slugify(anchor) if anchor else "")
            label = label or (anchor if not stem else self.pages.get(stem, page.strip()))
            return keep(f'<a href="{href}">{self.inline_plain(label)}</a>')

        def link(m):
            label, url = m.group(1), m.group(2)
            ext = ' rel="noopener"' if url.startswith("http") else ""
            return keep(f'<a href="{html.escape(url)}"{ext}>{self.inline_plain(label)}</a>')

        text = re.sub(r"\[\[([^\]]+)\]\]", wiki, text)
        text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", link, text)
        text = html.escape(text, quote=False)
        text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
        text = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<i>\1</i>", text)
        text = re.sub(r"\x00(\d+)\x00", lambda m: links[int(m.group(1))], text)
        return text

    # ---- blocks ----
    def render(self, md):
        lines = md.replace("\t", "    ").split("\n")
        title, body, toc = None, [], []
        i = 0
        while i < len(lines):
            line = lines[i]
            s = line.strip()
            if not s:
                i += 1
                continue
            if s.startswith("```"):
                lang = s[3:].strip()
                j = i + 1
                code = []
                while j < len(lines) and not lines[j].strip().startswith("```"):
                    code.append(lines[j])
                    j += 1
                cls = f' class="lang-{lang}"' if lang else ""
                body.append(f"<pre><code{cls}>" + html.escape("\n".join(code)) + "</code></pre>")
                i = j + 1
                continue
            m = re.match(r"(#{1,4})\s+(.*)", s)
            if m:
                level, text = len(m.group(1)), m.group(2).strip()
                if level == 1 and title is None:
                    title = text
                else:
                    level = max(level, 2)
                    inner = self.inline(text)
                    hid = slugify(inner)
                    if level <= 3:
                        toc.append((level, hid, inner))
                    body.append(f'<h{level} id="{hid}">{inner}<a class="anchor" href="#{hid}" aria-label="Link to this section">#</a></h{level}>')
                i += 1
                continue
            if s.startswith("|") and i + 1 < len(lines) and re.match(r"^\s*\|[\s:|-]+\|\s*$", lines[i + 1]):
                head = self.cells(s)
                rows = []
                j = i + 2
                while j < len(lines) and lines[j].strip().startswith("|"):
                    rows.append(self.cells(lines[j].strip()))
                    j += 1
                t = ["<div class=\"table\"><table>"]
                if any(c.strip() for c in head):
                    t.append("<thead><tr>" + "".join(f"<th>{self.inline(c)}</th>" for c in head) + "</tr></thead>")
                t.append("<tbody>")
                for r in rows:
                    t.append("<tr>" + "".join(f"<td>{self.inline(c)}</td>" for c in r) + "</tr>")
                t.append("</tbody></table></div>")
                body.append("".join(t))
                i = j
                continue
            if s.startswith(">"):
                j = i
                quote = []
                while j < len(lines) and lines[j].strip().startswith(">"):
                    quote.append(lines[j].strip()[1:].lstrip())
                    j += 1
                inner, _ = self.render_fragment("\n".join(quote))
                kind = "note"
                mk = re.match(r"<p><b>(Note|Tip|Warning|Online builds|Native only|Browser)</b>", inner)
                if mk:
                    kind = slugify(mk.group(1))
                body.append(f'<aside class="callout {kind}">{inner}</aside>')
                i = j
                continue
            if re.match(r"^(\s*)([-*]|\d+\.)\s+", line):
                j, html_list = self.parse_list(lines, i)
                body.append(html_list)
                i = j
                continue
            # a paragraph
            j = i
            para = []
            while j < len(lines) and lines[j].strip() and not re.match(r"^\s*(#{1,4}\s|```|\||>|[-*]\s|\d+\.\s)", lines[j]):
                para.append(lines[j].strip())
                j += 1
            if not para:  # (a line no rule took)
                para, j = [s], i + 1
            body.append("<p>" + self.inline(" ".join(para)) + "</p>")
            i = j
        return title, "\n".join(body), toc

    def render_fragment(self, md):
        _, body, toc = self.render(md)
        return body, toc

    @staticmethod
    def cells(row):
        row = row.strip()
        if row.startswith("|"):
            row = row[1:]
        if row.endswith("|"):
            row = row[:-1]
        cells, cur, code, depth = [], [], False, 0
        k = 0
        while k < len(row):
            ch = row[k]
            if ch == "`":
                code = not code
            if not code and row.startswith("[[", k):
                depth += 1
            if not code and row.startswith("]]", k) and depth:
                depth -= 1
            if ch == "\\" and k + 1 < len(row) and row[k + 1] == "|":
                cur.append("|")
                k += 2
                continue
            if ch == "|" and not code and not depth:
                cells.append("".join(cur).strip())
                cur = []
            else:
                cur.append(ch)
            k += 1
        cells.append("".join(cur).strip())
        return cells

    def parse_list(self, lines, i):
        indent = len(lines[i]) - len(lines[i].lstrip())
        ordered = bool(re.match(r"^\s*\d+\.", lines[i]))
        items = []
        j = i
        while j < len(lines):
            line = lines[j]
            if not line.strip():
                # a blank line ends the list unless an item of it (or a deeper line) follows
                k = j + 1
                if k < len(lines) and lines[k].strip() and len(lines[k]) - len(lines[k].lstrip()) >= indent and re.match(r"^\s*([-*]|\d+\.)\s+", lines[k]):
                    j = k
                    continue
                break
            ind = len(line) - len(line.lstrip())
            m = re.match(r"^(\s*)([-*]|\d+\.)\s+(.*)", line)
            if m and ind == indent:
                items.append([m.group(3)])
                j += 1
            elif m and ind > indent and items:
                k, sub = self.parse_list(lines, j)
                items[-1].append(("sub", sub))
                j = k
            elif ind > indent and items:  # a continuation line
                items[-1].append(line.strip())
                j += 1
            else:
                break
        tag = "ol" if ordered else "ul"
        out = [f"<{tag}>"]
        for it in items:
            text = " ".join(p for p in it if isinstance(p, str))
            subs = "".join(p[1] for p in it if not isinstance(p, str))
            out.append(f"<li>{self.inline(text)}{subs}</li>")
        out.append(f"</{tag}>")
        return j, "".join(out)


def build(src, out):
    """Renders src/*.md (site/wiki) into out (build/site/wiki), copying the rest (wiki.css)."""
    os.makedirs(out, exist_ok=True)
    texts = {}
    for name in sorted(os.listdir(src)):
        path = os.path.join(src, name)
        if name.endswith(".md"):
            texts[name[:-3]] = open(path, encoding="utf-8").read()
        else:
            with open(path, "rb") as a, open(os.path.join(out, name), "wb") as b:
                b.write(a.read())
    titles = {}
    for stem, text in texts.items():
        m = re.search(r"^#\s+(.+)$", text, re.M)
        titles[stem] = m.group(1).strip() if m else stem.replace("_", " ")
    wiki = Wiki(titles)
    sidebar, _ = wiki.render_fragment(texts.pop("sidebar", ""))
    # (the sidebar's headings get no ids or anchors: they'd clash with the article's)
    sidebar = re.sub(r'<h(\d) id="[^"]*">(.*?)<a class="anchor"[^>]*>#</a></h\1>', r"<h\1>\2</h\1>", sidebar)
    count = 0
    for stem, text in texts.items():
        title, body, toc = wiki.render(text)
        title = title or titles[stem]
        summary = re.sub(r"<[^>]+>", "", (re.search(r"<p>(.*?)</p>", body) or [None, ""])[1])[:200]
        toc_html = ""
        if len(toc) >= 3:
            items = "".join(f'<li class="l{lv}"><a href="#{hid}">{re.sub(r"<a class=.*", "", txt)}</a></li>' for lv, hid, txt in toc)
            toc_html = f'<nav class="toc" aria-label="Contents"><div class="toc-h">Contents</div><ol>{items}</ol></nav>'
        crumbs = "aura://wiki" if stem == "index" else f'<a href="index.html">Wiki</a> › {html.escape(title)}'
        page = TEMPLATE.format(title=html.escape(title), summary=html.escape(summary, quote=True), slug="" if stem == "index" else stem,
                               sidebar=sidebar.replace(f'href="{page_file(stem)}"', f'href="{page_file(stem)}" aria-current="page"'),
                               crumbs=crumbs, toc=toc_html, body=body, shutter=SHUTTER)
        with open(os.path.join(out, page_file(stem)), "w", encoding="utf-8") as f:
            f.write(page)
        count += 1
    missing = sorted(set(wiki.missing))
    return count, missing
