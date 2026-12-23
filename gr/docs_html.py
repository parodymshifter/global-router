#!/usr/bin/env python3
"""docs_html.py -- HTML versions of INTRODUCTION.md, USAGE.md and SETTINGS.md, cross-linked, at the repository root

  python3 gr/docs_html.py            write INTRODUCTION.html, USAGE.html and SETTINGS.html from the Markdown files
  python3 gr/docs_html.py --check    exit 1 if either HTML file differs from what the Markdown generates (CI runs
                                     this through gr/settings_check.py)
  python3 gr/docs_html.py --selftest

Why (the user, 2026-12-13; INTRODUCTION.md added the same day): like the recaps, each of these documents has an HTML version, rewritten every time either
Markdown file changes, with links between them so a reader can move from one to the other: a bar at the top of each page
names both (and the Glossary), a mention of the other file links to its page, and a setting's name links to its row in
the settings table. gr/settings_doc.py rewrites both pages whenever it rewrites SETTINGS.md; after editing USAGE.md by
hand, run this script (CI fails if a page is stale).

A small Markdown reader for the subset the two files use: headings, paragraphs, lists (nested, with continuation
paragraphs), tables, fenced code, HTML comments, and inline code, bold, italics, links and <br>. Standard library only;
the output has no timestamp, so it changes only when the Markdown does.
"""
import html
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PAGES = [  # (markdown, html, short name for the bar)
    ('INTRODUCTION.md', 'INTRODUCTION.html', 'Introduction'),
    ('USAGE.md', 'USAGE.html', 'Using the router'),
    ('SETTINGS.md', 'SETTINGS.html', 'Settings reference'),
]
HTML_OF = {md: out for md, out, _ in PAGES}
SETTING = re.compile(r'^(?:GR|VROUTE|[A-Z]{2}\d+ROUTE)_[A-Z0-9_]+$')
ITEM = re.compile(r'^(\s*)([-*]|\d+\.)\s+(.*)$')

CSS = """
:root {
  --paper: #f6f7f5; --sheet: #ffffff; --ink: #1b2124; --ink-soft: #4d585c; --rule: #d9dedc;
  --trace: #0b6e72; --trace-soft: #d7ecec; --code-bg: #eef1f0;
  --font-display: "Archivo", "Helvetica Neue", Arial, sans-serif;
  --font-body: "IBM Plex Sans", "Helvetica Neue", Arial, sans-serif;
  --font-mono: "IBM Plex Mono", ui-monospace, Menlo, Consolas, monospace;
}
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) {
  --paper: #121618; --sheet: #1a2023; --ink: #e3e8e6; --ink-soft: #a5b0b2; --rule: #2e3739;
  --trace: #5fc4c8; --trace-soft: #173436; --code-bg: #232b2e; color-scheme: dark; } }
:root[data-theme="dark"] {
  --paper: #121618; --sheet: #1a2023; --ink: #e3e8e6; --ink-soft: #a5b0b2; --rule: #2e3739;
  --trace: #5fc4c8; --trace-soft: #173436; --code-bg: #232b2e; color-scheme: dark; }
* { box-sizing: border-box; }
body { margin: 0; background: var(--paper); color: var(--ink); font: 16px/1.6 var(--font-body); }
.bar { position: sticky; top: 0; z-index: 2; background: var(--sheet); border-bottom: 1px solid var(--rule);
  padding: 10px 16px; display: flex; flex-wrap: wrap; gap: 6px 18px; align-items: baseline; }
.bar .proj { font: 700 15px var(--font-display); letter-spacing: .02em; margin-right: 8px; }
.bar a { color: var(--ink-soft); text-decoration: none; font-weight: 500; padding: 2px 0; }
.bar a:hover { color: var(--trace); }
.bar a.here { color: var(--trace); border-bottom: 2px solid var(--trace); }
main { max-width: 980px; margin: 0 auto; padding: 24px 16px 64px; }
h1, h2, h3, h4 { font-family: var(--font-display); line-height: 1.25; text-wrap: balance; scroll-margin-top: 96px; }
p[id] { scroll-margin-top: 96px; }
p:target { background: var(--trace-soft); }
h1 { font-size: 2rem; margin: .4em 0 .6em; }
h2 { font-size: 1.45rem; margin: 2em 0 .6em; padding-top: .6em; border-top: 1px solid var(--rule); }
h3 { font-size: 1.15rem; margin: 1.6em 0 .4em; }
h4 { font-size: 1rem; margin: 1.3em 0 .3em; }
p, li { max-width: 72ch; }
a { color: var(--trace); }
code { font: .88em var(--font-mono); background: var(--code-bg); padding: .1em .3em; border-radius: 3px;
  overflow-wrap: anywhere; }
a code { color: inherit; }
pre { background: var(--code-bg); padding: 12px 14px; border-radius: 6px; overflow-x: auto; }
pre code { background: none; padding: 0; font-size: .86em; overflow-wrap: normal; }
.toc { background: var(--sheet); border: 1px solid var(--rule); border-radius: 6px; padding: 10px 18px; }
.toc p { margin: 0 0 4px; font: 600 13px var(--font-display); text-transform: uppercase; letter-spacing: .06em;
  color: var(--ink-soft); }
.toc ul { margin: 0; padding-left: 18px; columns: 2 16em; }
.table-wrap { overflow-x: auto; margin: 1em 0; }
table { border-collapse: collapse; font-size: .9rem; background: var(--sheet); }
th, td { border: 1px solid var(--rule); padding: 5px 8px; text-align: left; vertical-align: top; }
th { background: var(--trace-soft); font-family: var(--font-display); font-weight: 600; }
tr:target td { background: var(--trace-soft); }
td:first-child code { white-space: nowrap; }
"""


def slug(text, used):
    """A page anchor made from heading text, not yet in `used` (and added to it)."""
    s = re.sub(r'<[^>]+>', '', text)
    s = re.sub(r'[^a-z0-9]+', '-', html.unescape(s).lower()).strip('-') or 'section'
    base, k = s, 2
    while s in used:
        s, k = f'{base}-{k}', k + 1
    used.add(s)
    return s


def link_target(url):
    """A link to the other Markdown file goes to its HTML page; anything else is left as written."""
    path, _, frag = url.partition('#')
    if path in HTML_OF:
        return HTML_OF[path] + (f'#{frag}' if frag else '')
    return url


def inline(text, here):
    """Inline Markdown to HTML. Code spans are set aside first (their text is literal, and bold or italic markers around
    them still pair up), then links, bold, italics and <br>, then the code spans are put back."""
    codes = []

    def keep(m):
        """Sets one code span aside, linked if it names a page or a setting."""
        body = m.group(1)
        code = f'<code>{html.escape(body, quote=False)}</code>'
        if body in HTML_OF and HTML_OF[body] != here:
            code = f'<a href="{HTML_OF[body]}">{code}</a>'
        elif SETTING.match(body):
            code = f'<a href="{"" if here == "SETTINGS.html" else "SETTINGS.html"}#{body}">{code}</a>'
        codes.append(code)
        return f'\x00{len(codes) - 1}\x00'
    s = re.sub(r'`([^`]*)`', keep, text)
    s = html.escape(s, quote=False).replace('&lt;br&gt;', '<br>')

    def link(m):
        """Turns one Markdown link into an HTML link."""
        label = re.sub(r'\x00(\d+)\x00', lambda c: re.sub(r'</?a[^>]*>', '', codes[int(c.group(1))]), m.group(1))
        return f'<a href="{html.escape(link_target(m.group(2)))}">{label}</a>'
    s = re.sub(r'\[([^\]]+)\]\(([^)\s]+)\)', link, s)
    s = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', s)
    s = re.sub(r'(?<![\w*\\])\*(?=\S)(.+?)(?<=\S)\*(?![\w*])', r'<em>\1</em>', s)
    s = s.replace('\\*', '*')
    return re.sub(r'\x00(\d+)\x00', lambda c: codes[int(c.group(1))], s)


def indent_of(line):
    """How many spaces the line starts with."""
    return len(line) - len(line.lstrip(' '))


def skip_comment(lines, i):
    """The line after the HTML comment that starts at line i."""
    while i < len(lines) and '-->' not in lines[i]:
        i += 1
    return i + 1


def code_block(lines, i):
    """The fenced code block starting at line i, and the line after it."""
    j = i + 1
    while j < len(lines) and not lines[j].startswith('```'):
        j += 1
    return '<pre><code>' + html.escape('\n'.join(lines[i + 1:j]), quote=False) + '</code></pre>', j + 1


def heading(m, here, used, toc):
    """A heading from its match; a second-level one is also noted in toc."""
    level, text = len(m.group(1)), inline(m.group(2), here)
    ident = slug(text, used)
    if level == 2:
        toc.append((ident, text))
    return f'<h{level} id="{ident}">{text}</h{level}>'


def table_block(lines, i, here):
    """The table starting at line i, and the line after it."""
    j = i
    while j < len(lines) and lines[j].startswith('|'):
        j += 1
    return table(lines[i:j], here), j


def paragraph(lines, i, here):
    """The paragraph starting at line i, and the line after it."""
    j = i
    while (j < len(lines) and lines[j].strip() and not lines[j].startswith(('#', '|', '```'))
           and not ITEM.match(lines[j]) and not lines[j].lstrip().startswith('<!--')):
        j += 1
    return '<p>' + inline(' '.join(x.strip() for x in lines[i:j]), here) + '</p>', j


def blocks(lines, here, used, toc):
    """Turns Markdown lines into a list of HTML blocks; headings are also noted in toc."""
    out, i = [], 0
    while i < len(lines):
        line = lines[i]
        if not line.strip():
            i += 1
            continue
        if line.lstrip().startswith('<!--'):
            i = skip_comment(lines, i)
            continue
        m = re.match(r'^(#{1,4})\s+(.*)$', line)
        if line.startswith('```'):
            block, i = code_block(lines, i)
        elif m:
            block, i = heading(m, here, used, toc), i + 1
        elif line.startswith('|'):
            block, i = table_block(lines, i, here)
        elif ITEM.match(line):
            block, i = parse_list(lines, i, here, used, toc)
        else:
            block, i = paragraph(lines, i, here)
        out.append(block)
    return out


def cells(row):
    """The cells of one Markdown table row."""
    row = row.strip()
    row = row.removeprefix('|')
    row = row.removesuffix('|')
    return [c.strip() for c in re.split(r'(?<!\\)\|', row)]


def table(rows, here):
    """A Markdown table as HTML; a setting's row gets the setting's name as its anchor."""
    head = cells(rows[0])
    body = [cells(r) for r in rows[2:]] if len(rows) > 1 and re.match(r'^\|[\s:|-]+\|?$', rows[1]) else \
        [cells(r) for r in rows[1:]]
    t = ['<div class="table-wrap"><table>', '<thead><tr>' + ''.join(f'<th>{inline(c, here)}</th>' for c in head)
         + '</tr></thead>', '<tbody>']
    for r in body:
        m = re.fullmatch(r'`([A-Z0-9_]+)`', r[0]) if r else None
        ident = f' id="{r[0][1:-1]}"' if m and SETTING.match(m.group(1)) and here == 'SETTINGS.html' else ''
        t.append(f'<tr{ident}>' + ''.join(f'<td>{inline(c, here)}</td>' for c in r) + '</tr>')
    t.append('</tbody></table></div>')
    return '\n'.join(t)


def after_blank(lines, i, base):
    """Whether a list indented by `base` goes on after the blank line i, and the line to read next."""
    j = i
    while j < len(lines) and not lines[j].strip():
        j += 1
    if j == len(lines):
        return False, i
    indent = indent_of(lines[j])
    if indent > base:
        return True, i + 1
    return indent == base and bool(ITEM.match(lines[j])), j if indent == base else i


def list_items(lines, i, base, ordered):
    """The lines of each item of the list starting at line i, and the line after the list."""
    items = []
    while i < len(lines):
        line = lines[i]
        m = ITEM.match(line)
        if not line.strip():
            more, j = after_blank(lines, i, base)
            if not more:
                break
            if items:
                items[-1].append('')
            i = j
            continue
        if m and indent_of(line) == base:
            if m.group(2)[0].isdigit() != ordered:
                break
            items.append([m.group(3)])
        elif indent_of(line) > base and items:
            items[-1].append(line[min(indent_of(line), base + 2):])
        else:
            break
        i += 1
    return items, i


def parse_list(lines, i, here, used, toc):
    """Reads the list starting at line i: its HTML and the line after it."""
    ordered = ITEM.match(lines[i]).group(2)[0].isdigit()
    items, i = list_items(lines, i, indent_of(lines[i]), ordered)
    tag = 'ol' if ordered else 'ul'
    parts = [f'<{tag}>']
    for item in items:
        inner = blocks(item, here, used, toc)
        # a list item that is one paragraph (possibly with a nested list) is written without its <p>
        if inner and inner[0].startswith('<p>') and not any(x.startswith('<p>') for x in inner[1:]):
            inner[0] = inner[0][3:-4]
        parts.append('<li>' + '\n'.join(inner) + '</li>')
    parts.append(f'</{tag}>')
    return '\n'.join(parts), i


def glossary_aliases():
    """Glossary entry names (and each part of a combined name) -> the entry's anchor, from gr/settings_glossary.md."""
    aliases = {}
    text = open(os.path.join(HERE, 'settings_glossary.md')).read()
    for raw in re.findall(r'^\*\*(.+?)\.\*\*', text, re.MULTILINE):
        name = raw.replace('\\', '').lower()
        ident = 'g-' + re.sub(r'[^a-z0-9]+', '-', name).strip('-')
        aliases.setdefault(name, ident)
        for part in re.split(r',| and |\(|\)|:', name):
            part = part.strip().strip('"')
            if part:
                aliases.setdefault(part, ident)
    return aliases


def link_italics(body, aliases, page):
    """Each italic word that names a glossary entry links to it (on another page, to SETTINGS.html, anchor entry)."""
    def link(m):
        """Links one italic word to its glossary entry, if it has one."""
        word = re.sub(r'<[^>]+>', '', m.group(1)).lower()
        for w in (word, word.removesuffix('s'), word.removesuffix('es'),
                  word + 's'):
            if w in aliases:
                return f'<a href="{page}#{aliases[w]}"><em>{m.group(1)}</em></a>'
        return m.group(0)
    return [re.sub(r'(?<!">)<em>([^<]+)</em>', link, b) for b in body]


def glossary_links(body):
    """Each glossary entry (a paragraph starting with a bold name) gets an anchor, and each italic word in the glossary
    that names an entry links to it, so a reader can follow a word to its meaning."""
    start = next((k for k, b in enumerate(body) if b.startswith('<h2 id="glossary"')), None)
    if start is None:
        return body
    aliases = {}
    for k in range(start, len(body)):
        m = re.match(r'<p><strong>(.+?)\.</strong>', body[k])
        if not m:
            continue
        ident = 'g-' + re.sub(r'[^a-z0-9]+', '-', re.sub(r'<[^>]+>', '', m.group(1)).lower()).strip('-')
        body[k] = f'<p id="{ident}">' + body[k][3:]
        name = re.sub(r'<[^>]+>', '', m.group(1)).lower()
        aliases.setdefault(name, ident)
        for part in re.split(r',| and |\(|\)|:', name):
            part = part.strip().strip('"')
            if part:
                aliases.setdefault(part, ident)

    body[start:] = link_italics(body[start:], aliases, '')
    return body


def page_bar(md_name, here):
    """The bar naming every page, on top of each."""
    bar = ['<nav class="bar"><span class="proj">Global Router</span>']
    for _md, out, label in PAGES:
        cls = ' class="here"' if out == here else ''
        bar.append(f'<a href="{out}"{cls}>{label}</a>')
    bar.append('<a href="SETTINGS.html#glossary">Glossary</a>')
    bar.append(f'<a href="{md_name}">Markdown source</a></nav>')
    return ''.join(bar)


def with_contents(body, toc):
    """The blocks with the table of contents after the first heading and its opening paragraphs."""
    if not toc:
        return body
    toc_html = ('<nav class="toc"><p>On this page</p><ul>'
                + ''.join(f'<li><a href="#{a}">{t}</a></li>' for a, t in toc) + '</ul></nav>')
    first_h2 = next((k for k, b in enumerate(body) if b.startswith('<h2')), len(body))
    return body[:first_h2] + [toc_html] + body[first_h2:]


def render(md_name):
    """The whole HTML page of one Markdown file."""
    here = HTML_OF[md_name]
    text = open(os.path.join(ROOT, md_name)).read()
    toc = []
    body = blocks(text.split('\n'), here, set(), toc)
    title = next((re.sub(r'<[^>]+>', '', b.split('>', 1)[1].rsplit('<', 1)[0]) for b in body
                  if b.startswith('<h1')), md_name)
    title = html.unescape(title)
    if here == 'SETTINGS.html':
        body = glossary_links(body)
    elif here == 'INTRODUCTION.html':
        body = link_italics(body, glossary_aliases(), 'SETTINGS.html')
    return '\n'.join([
        '<!doctype html>', '<html lang="en">', '<head>', '<meta charset="utf-8">',
        '<meta name="viewport" content="width=device-width, initial-scale=1">',
        f'<title>{html.escape(title)}</title>',
        f'<!-- Generated by gr/docs_html.py from {md_name}. Do not edit by hand: edit {md_name} and rerun it. -->',
        '<link rel="preconnect" href="https://fonts.googleapis.com">',
        '<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>',
        '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Archivo:wght@600;700&'
        'family=IBM+Plex+Sans:ital,wght@0,400;0,500;0,600;1,400&family=IBM+Plex+Mono:wght@400;500&display=swap">',
        '<style>' + CSS + '</style>', '</head>', '<body>', page_bar(md_name, here), '<main>']
        + with_contents(body, toc) + ['</main>', '</body>', '</html>', ''])


def stale():
    """The HTML pages that differ from what their Markdown gives now."""
    bad = []
    for md, out, _ in PAGES:
        path = os.path.join(ROOT, out)
        if (open(path).read() if os.path.exists(path) else '') != render(md):
            bad.append(out)
    return bad


def write():
    """Writes every HTML page; returns their names."""
    for md, out, _ in PAGES:
        open(os.path.join(ROOT, out), 'w').write(render(md))
    return [out for _, out, _ in PAGES]


def check_inline(check):
    """The self test of text inside a line: code, links, bold and italics."""
    check('code literal', inline('`<id> *x*`', 'USAGE.html'), '<code>&lt;id&gt; *x*</code>')
    check('other page', inline('see [`SETTINGS.md`](SETTINGS.md)', 'USAGE.html'),
          '<a href="SETTINGS.html"><code>SETTINGS.md</code></a>')
    check('other page, bare', inline('in `USAGE.md`', 'SETTINGS.html'), '<a href="USAGE.html"><code>USAGE.md</code></a>')
    check('setting from usage', inline('`PD39ROUTE_SKIP_GIANT`', 'USAGE.html'), 'href="SETTINGS.html#PD39ROUTE_SKIP_GIANT"')
    check('setting on its page', inline('`VROUTE_EPS`', 'SETTINGS.html'), 'href="#VROUTE_EPS"')
    check('bold, italics', inline('**a** and *b* but 2 * 3 * 4', 'USAGE.html'),
          '<strong>a</strong> and <em>b</em> but 2 * 3 * 4')
    check('br kept, tags escaped', inline('x<br>y <b>', 'USAGE.html'), 'x<br>y &lt;b&gt;')
    check('bold around code', inline('**`.net`** (the nets file) has *access points*', 'USAGE.html'),
          '<strong><code>.net</code></strong> (the nets file) has <em>access points</em>')
    check('external link', inline('[ISPD](https://www.ispd.cc/x.html)', 'USAGE.html'),
          '<a href="https://www.ispd.cc/x.html">ISPD</a>')


def check_blocks(check):
    """The self test of lists, tables and headings."""
    lst = blocks(['- one', '  - nested', '', '  more', '- two', 'after'], 'USAGE.html', set(), [])
    check('nested list', '\n'.join(lst), '<li><p>one</p>\n<ul>\n<li>nested</li>\n</ul>\n<p>more</p></li>')
    check('list ends', '\n'.join(lst), '<li>two</li>\n</ul>\n<p>after</p>')
    tb = table(['| a | b |', '|---|---|', '| `VROUTE_EPS` | x<br>y |'], 'SETTINGS.html')
    check('row anchor', tb, '<tr id="VROUTE_EPS">')
    check('heading ids unique', '\n'.join(blocks(['## A', '## A'], 'USAGE.html', set(), [])), 'id="a-2"')


def check_pages(check):
    """The self test of the real pages: the links between them and into the glossary."""
    for md, out, _ in PAGES:
        page = render(md)
        other = [o for _, o, _ in PAGES if o != out][0]
        check(f'{out} links to {other}', page, f'href="{other}"')
        check(f'{out} glossary link', page, 'href="SETTINGS.html#glossary"')
    check('glossary anchor', render('SETTINGS.md'), 'id="glossary"')
    intro = render('INTRODUCTION.md')
    check('intro links a glossary word', intro, '<a href="SETTINGS.html#g-silicon-and-wafer"><em>silicon</em></a>')
    check('intro links usage', intro, 'href="USAGE.html"')
    settings_page = render('SETTINGS.md')
    for ident in sorted(set(glossary_aliases().values())):
        check(f'glossary anchor {ident} exists', settings_page, f'<p id="{ident}">')
    g = glossary_links(['<h2 id="glossary">G</h2>', '<p><strong>Net and pin.</strong> joins <em>pins</em> and <em>x</em></p>'])
    check('glossary entry anchor', g[1], '<p id="g-net-and-pin">')
    check('glossary plural link', g[1], '<a href="#g-net-and-pin"><em>pins</em></a>')
    check('glossary unknown word', g[1], ' <em>x</em>')


def selftest():
    """The self test: small pieces of Markdown and the HTML they must give."""
    fails = []

    def check(name, got, want):
        """Notes a failure if `want` is not in `got`."""
        if want not in got:
            fails.append(f'{name}: {want!r} not in {got!r}')
    check_inline(check)
    check_blocks(check)
    check_pages(check)
    if fails:
        print('docs_html selftest: FAIL\n  ' + '\n  '.join(fails))
        return 1
    print('docs_html selftest: PASS')
    return 0


def main():
    """The command line: the self test, the check that pages are current, or writing them."""
    if '--selftest' in sys.argv:
        return selftest()
    if '--check' in sys.argv:
        bad = stale()
        if bad:
            print(f'docs_html: {", ".join(bad)} out of date; run python3 gr/docs_html.py')
            return 1
        print('docs_html: ' + ', '.join(o for _, o, _ in PAGES) + ' are current')
        return 0
    print('docs_html: wrote ' + ', '.join(write()))
    return 0


if __name__ == '__main__':
    sys.exit(main())
