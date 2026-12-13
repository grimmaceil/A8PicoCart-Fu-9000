#!/usr/bin/env python3
"""The manual, "A8PicoCart Manual.pdf", from its pages (docs/manual/*.md, in
the order of docs/manual/README.md): one HTML file, printed to PDF by Edge or Chrome.
  python tools/mkmanual.py [--html-only]
Markdown as the pages use it: # headings, paragraphs, - and 1. lists (one
level of nesting), | tables |, ``` blocks, > quotes, `code`, **bold**,
*italic*, [links](Page.md#anchor), ![pictures](path). Links to other pages
become links inside the PDF; pictures are read relative to the pages."""
import html, os, re, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAN, OUT = os.path.join(ROOT, 'docs', 'manual'), os.path.join(ROOT, 'A8PicoCart Manual.pdf')
slug = lambda s: re.sub(r'[^\w\- ]', '', s.lower()).strip().replace(' ', '-')

def inline(t, page):
	t = html.escape(t, quote=False)
	t = re.sub(r'`([^`]+)`', r'<code>\1</code>', t)
	def img(m):
		src = m.group(2)
		if not re.match(r'[a-z]+:', src): src = 'file:///' + os.path.normpath(os.path.join(MAN, src)).replace('\\', '/')
		return f'<img alt="{m.group(1)}" src="{src}">'
	t = re.sub(r'!\[([^\]]*)\]\(([^)\s]+)\)', img, t)
	def link(m):
		url = m.group(2)
		if not re.match(r'[a-z]+:', url):	# a page (Page.md), maybe with #anchor: inside the PDF
			p, _, a = url.partition('#'); p = p[:-3] if p.endswith('.md') else p
			url = '#' + (a or 'page-' + slug(p.replace('-', ' ') or page))
		return f'<a href="{url}">{m.group(1)}</a>'
	t = re.sub(r'(?<!!)\[([^\]]+)\]\(([^)\s]+)\)', link, t)
	t = re.sub(r'\*\*([^*]+)\*\*', r'<b>\1</b>', t)
	return re.sub(r'(?<![\w*])\*([^*\s][^*]*)\*(?![\w*])', r'<i>\1</i>', t)

def page_html(md, page):
	out, lines, i = [f'<section id="page-{slug(page.replace("-", " "))}">'], md.splitlines(), 0
	while i < len(lines):
		l = lines[i]
		if not l.strip(): i += 1; continue
		if l.startswith('```'):
			j = i + 1
			while j < len(lines) and not lines[j].startswith('```'): j += 1
			out.append('<pre>' + html.escape('\n'.join(lines[i+1:j])) + '</pre>'); i = j + 1; continue
		m = re.match(r'(#{1,4}) (.*)', l)
		if m:
			h = m.group(2); out.append(f'<h{len(m.group(1))} id="{slug(h)}">{inline(h, page)}</h{len(m.group(1))}>'); i += 1; continue
		if l.startswith('|'):
			rows = []
			while i < len(lines) and lines[i].startswith('|'): rows.append([c.strip() for c in lines[i].strip().strip('|').split('|')]); i += 1
			t = '<table><tr>' + ''.join(f'<th>{inline(c, page)}</th>' for c in rows[0]) + '</tr>'
			t += ''.join('<tr>' + ''.join(f'<td>{inline(c, page)}</td>' for c in r) + '</tr>' for r in rows[2:])
			out.append(t + '</table>'); continue
		if l.startswith('> '):
			q = []
			while i < len(lines) and lines[i].startswith('>'): q.append(lines[i][1:].strip()); i += 1
			out.append('<blockquote>' + inline(' '.join(q), page) + '</blockquote>'); continue
		m = re.match(r'(\s*)([-*]|\d+\.) ', l)
		if m:	# a list: items, their continuation lines, one nested level
			tag = 'ol' if m.group(2)[0].isdigit() else 'ul'; items = []
			while i < len(lines) and lines[i].strip():
				lm = re.match(r'(\s*)([-*]|\d+\.) (.*)', lines[i])
				if lm: items.append([len(lm.group(1)) > 1, lm.group(3)])
				else: items[-1][1] += ' ' + lines[i].strip()
				i += 1
			s, sub = f'<{tag}>', False
			for nested, text in items:
				if nested and not sub: s += '<ul>'; sub = True
				if not nested and sub: s += '</ul>'; sub = False
				s += f'<li>{inline(text, page)}</li>'
			out.append(s + ('</ul>' if sub else '') + f'</{tag}>'); continue
		p = []
		while i < len(lines) and lines[i].strip() and not re.match(r'(#{1,4} |\||> |```|\s*([-*]|\d+\.) )', lines[i]): p.append(lines[i].strip()); i += 1
		out.append('<p>' + inline(' '.join(p), page) + '</p>')
	return '\n'.join(out) + '</section>'

order = re.findall(r'\]\(([^)#]+)\.md\)', open(os.path.join(MAN, 'README.md'), encoding='utf-8').read())
body = '\n'.join(page_html(open(os.path.join(MAN, p + '.md'), encoding='utf-8').read(), p) for p in order)
cover = open(os.path.join(ROOT, 'tools', 'manual-cover.html'), encoding='utf-8').read().replace('RAW/', 'file:///' + ROOT.replace('\\', '/') + '/')
cover += open(os.path.join(ROOT, 'tools', 'manual-warning.html'), encoding='utf-8').read()	# the warning page after the cover
css = open(os.path.join(ROOT, 'tools', 'manual.css'), encoding='utf-8').read()
doc = f'<!DOCTYPE html><html><head><meta charset="utf-8"><title>A8PicoCart Fu 9000 Manual</title><style>{css}</style></head><body>{cover}{body}</body></html>'
tmp = os.path.join(ROOT, 'build', 'manual.html'); os.makedirs(os.path.dirname(tmp), exist_ok=True)
open(tmp, 'w', encoding='utf-8').write(doc)
if '--html-only' in sys.argv: print(tmp); sys.exit()
for b in (r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Google\Chrome\Application\chrome.exe', 'chromium', 'google-chrome'):
	if os.path.exists(b) or not b.startswith('C:'):
		try: subprocess.run([b, '--headless=new', '--disable-gpu', '--no-pdf-header-footer', '--allow-file-access-from-files', f'--print-to-pdf={OUT}', 'file:///' + tmp.replace('\\', '/')], check=True, capture_output=True, timeout=120); break
		except (OSError, subprocess.CalledProcessError): continue
print(OUT)
