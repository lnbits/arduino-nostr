"""Render the portable static site, its Markdown mirrors and both LLM files."""

import argparse
import html
import json
import posixpath
import re
from html.parser import HTMLParser
from pathlib import Path
from string import Template
from urllib.parse import urlsplit
from zipfile import ZipFile

from markdown_it import MarkdownIt
from pygments import highlight
from pygments.formatters import HtmlFormatter
from pygments.lexers import BashLexer, CppLexer

from projects import arduino, build, config, downloads, root, version

site = root / "gh-pages"
templates = root / "tools/pages"
repo = "https://github.com/lnbits/arduino-nostr"
base = "https://lnbits.github.io/arduino-nostr/"
pages = {
    "index": (
        "Get started",
        "README.md",
        "Install Arduino Nostr on an ESP32 and read a public note without a key.",
    ),
    "examples": (
        "Example sketches",
        "docs/examples.md",
        "Download sketches and PlatformIO projects, set credentials and interpret Serial Monitor output.",
    ),
    "projects": (
        "Project guides",
        "docs/projects.md",
        "Build a relay monitor, an AMOLED desk display or a two-board telemetry link.",
    ),
    "migration": (
        "Upgrade from 0.2",
        "docs/migration.md",
        "Replace the old event manager, filters, queues and callbacks.",
    ),
    "api": (
        "API reference",
        "docs/index.md",
        "Client lifecycle, memory budgets, subscriptions, delivery, encryption and diagnostics.",
    ),
    "dependencies": (
        "Boards and libraries",
        "docs/dependencies.md",
        "Choose board settings, install the optional display library and find licenses.",
    ),
}
groups = {"Guides": list(pages)[:4], "Reference": list(pages)[4:]}
locations = {value[1]: key for key, value in pages.items()}
sketches = {p.stem: p.read_text() for p in sorted((root / "examples").glob("*/*.ino"))}
md = MarkdownIt("commonmark", {"html": False}).enable("table")
format_code = HtmlFormatter(nowrap=True)
icons = {
    "menu": "M3 6h18M3 12h18M3 18h18",
    "glass": "M18 10a8 8 0 1 1-16 0 8 8 0 1 1 16 0M16 16l6 6",
    "moon": "M20 14a9 9 0 0 1-11-11 9 9 0 1 0 11 11Z",
    "file": "M5 3h10l4 4v14H5zM14 3v5h5M8 12h8M8 16h6",
    "github": "M8 21v-3c-3 1-4-1-4-1l-1-2m5 6v-4c0-1 .2-1.5.7-2C5 15 2 14 2 9a5 5 0 0 1 1.5-3.7C3 4 3.2 3 3.6 2c1.2 0 2.8.8 4 1.6a15 15 0 0 1 8.8 0C17.6 2.8 19 2 20.4 2c.4 1 .5 2 0 3.3A5 5 0 0 1 22 9c0 5-3 6-6.7 6 .5.5.7 1.1.7 2v4",
    "download": "M12 2v13M7 10l5 5 5-5M4 15v6h16v-6",
    "index": "M3 5h7l2 2 2-2h7v14h-7l-2 2-2-2H3zM12 7v14",
    "projects": "M12 3l10 5-10 5L2 8zM2 12l10 5 10-5M2 16l10 5 10-5",
    "examples": "M7 6l-6 6 6 6M17 6l6 6-6 6M14 3l-4 18",
    "migration": "M3 7h17l-5-5M21 17H4l5 5",
    "api": "M9 3H7v6l-3 3 3 3v6h2M15 3h2v6l3 3-3 3v6h-2",
    "dependencies": "M12 2l9 5v10l-9 5-9-5V7zM3 7l9 5 9-5m-9 5v10",
}


def icon(name):
    return (
        f'<svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" '
        f'stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'
        f'<path d="{icons[name]}"/></svg>'
    )


def slugify(text):
    return re.sub(r"[^a-z0-9 -]", "", text.lower()).strip().replace(" ", "-")


def relink(text, path, suffix, absolute=False):
    def replace(match):
        href = match[1]
        if href.startswith(("https://", "http://", "#")):
            return match[0]
        relative, _, fragment = href.partition("#")
        source = posixpath.normpath(posixpath.join(posixpath.dirname(path), relative))
        if not (root / source).is_file() or source.startswith("../"):
            raise ValueError(f"Invalid link in {path}: {source}")
        if source in locations:
            target = locations[source] + suffix
        elif source.startswith("docs/maintainers/"):
            raise ValueError(f"Maintainer link in user guide {path}: {source}")
        elif source.endswith(".ino") and path == pages["examples"][1]:
            target = "downloads/" + Path(source).name
        elif source.endswith(".ino"):
            target = "examples" + suffix + "#" + Path(source).stem.lower()
        elif source == "src/Nostr.h":
            target = "api" + suffix + "#public-header"
        else:
            target = repo + "/blob/main/" + source
        if absolute and not target.startswith("https:"):
            target = base + target
        return "](" + target + ("#" + fragment if fragment else "") + ")"

    return re.sub(r"\]\(([^)]+)\)", replace, text)


def code_panel(code, name):
    lexer = BashLexer() if name in ("sh", "bash") else CppLexer()
    body = highlight(code, lexer, format_code)
    return (
        f'<div class="code"><div><span>{html.escape(name)}</span>'
        f'<button class="copy">Copy</button></div><pre tabindex="0"><code>{body}</code></pre></div>'
    )


def fence(tokens, idx, options, env):
    token = tokens[idx]
    return code_panel(token.content, token.info.strip() or "C++")


def project_links(name):
    return (
        f'<div class="project-links"><a download href="downloads/{name}.ino">'
        f'{icon("download")}Arduino sketch</a><a download href="downloads/{name}-PlatformIO.zip">'
        f'{icon("download")}PlatformIO project</a></div>'
    )


def render(slug, source, path, search):
    if slug == "examples":
        # Source and project downloads are directly below each description.
        source = re.sub(
            r"\[([A-Za-z0-9]+\.ino)\]\(\.\./examples/[^)]+\)", r"`\1`", source
        )
    tokens = md.parse(relink(source, path, ".html"))
    toc = []
    codes = {"diagnostics": "Error code", "publishing": "Outcome"}
    ref = ""
    row = None
    for i, t in enumerate(tokens):
        if t.type == "heading_open":
            title = tokens[i + 1].content.replace("`", "")
            ref = slugify(title)
            t.attrSet("id", ref)
            if t.tag != "h1":
                toc.append((t.tag, ref, title))
            search.append([title, pages[slug][0], slug + ".html#" + ref])
        elif slug == "api" and ref in codes:
            # Let a search for a Serial Monitor code land on its own advice.
            if t.type == "table_open":
                t.attrSet("class", "codes")
            elif t.type == "tr_open" and tokens[i + 1].type == "td_open":
                row, cells = t, []
            elif row is not None and t.type == "inline":
                cells.append(t.content.strip("`"))
            elif row is not None and t.type == "tr_close":
                number, name, _ = cells
                label = f"{codes[ref]} {number}"
                anchor = slugify(label)
                row.attrSet("id", anchor)
                search.append([f"{label} · {name}", pages[slug][0], f"api.html#{anchor}"])
                row = None
    md.renderer.rules["fence"] = fence
    body = md.renderer.render(tokens, md.options, {})
    body = body.replace("<table", '<div class="table" tabindex="0"><table').replace(
        "</table>", "</table></div>"
    )
    if slug in ("index", "examples"):
        intro = (
            f'<div class="actions"><a class="primary" download href="downloads/{arduino}">'
            f'{icon("download")}Arduino library ZIP</a>'
        )
        if slug == "index":
            intro += (
                '<a download href="downloads/ReadNote-PlatformIO.zip">'
                f'{icon("download")}ReadNote for PlatformIO</a></div>'
            )
            # The Markdown guides keep a static comparison. On the site the
            # interactive picker replaces that table when scripts are enabled.
            start = body.index('<h2 id="choose-a-memory-profile">')
            table = body.index('<div class="table"', start)
            body = body[:table] + (templates / "profiles.html").read_text() + body[table:]
        else:
            intro += '<a href="projects.html">Project guides →</a></div>'
        body = body.replace("</p>", "</p>" + intro, 1)
    if slug == "examples":
        for name, sketch in sketches.items():
            pattern = f'<h2 id="{name.lower()}">{name}</h2>'
            if body.count(pattern) != 1:
                raise ValueError(f"Missing example guide for {name}")
            extra = (
                project_links(name)
                + "<details><summary>View sketch</summary>"
                + code_panel(sketch, name + ".ino")
                + "</details>"
            )
            end = body.find("<h2 ", body.index(pattern) + len(pattern))
            if end == -1:
                end = len(body)
            body = body[:end] + extra + body[end:]
    if slug == "api":
        body += (
            '<h2 id="public-header">Public header</h2><details><summary>View Nostr.h</summary>'
            + code_panel((root / "src/Nostr.h").read_text(), "Nostr.h")
            + "</details>"
        )
        toc.append(("h2", "public-header", "Public header"))
    return body, toc


def template(slug, content, toc):
    nav = ""
    for group, names in groups.items():
        nav += f"<h2>{group}</h2>"
        for name in names:
            here = ' aria-current="page"' if name == slug else ""
            nav += f'<a href="{name}.html"{here}>{icon(name)}{pages[name][0]}</a>'
    side = "<h2>On this page</h2>" if toc else ""
    for level, ref, label in toc:
        side += f'<a class="{level}" href="#{ref}">{html.escape(label)}</a>'
    order = list(pages)
    index = order.index(slug)
    paging = ""
    for idx, before, after in ((index - 1, "← ", ""), (index + 1, "", " →")):
        if 0 <= idx < len(order):
            name = order[idx]
            paging += f'<a href="{name}.html">{before}{pages[name][0]}{after}</a>'
    return Template((templates / "shell.html").read_text()).substitute(
        title=pages[slug][0],
        description=pages[slug][2],
        slug=slug,
        content=content,
        repo=repo,
        version=version,
        nav=nav,
        toc=side,
        paging=paging,
        group=next(g for g in groups if slug in groups[g]),
        **{k: icon(k) for k in ("file", "menu", "moon", "glass", "github")},
    )


def generate():
    files, search = {}, []
    for slug, (_, path, description) in pages.items():
        source = (root / path).read_text()
        if slug == "index":
            # The repository README links to the site. Here we offer the ZIPs directly.
            source = source.replace(f"[Arduino and PlatformIO downloads]({base})\n\n", "")
        body, toc = render(slug, source, path, search)
        files[slug + ".html"] = template(slug, body, toc)
        article = relink(source, path, ".md", absolute=True)
        if slug == "index":
            article = article.replace(
                "\n## Read a public note",
                f"\n[Arduino library ZIP]({base}downloads/{arduino}) · "
                f"[ReadNote for PlatformIO]({base}downloads/ReadNote-PlatformIO.zip)\n"
                "\n## Read a public note",
                1,
            )
        if slug == "examples":
            article = article.replace(
                "Nostr ZIP", f"[Nostr ZIP]({base}downloads/{arduino})", 1
            )
            for name, code in sketches.items():
                article += f"\n## {name}.ino\n\n```cpp\n{code.rstrip()}\n```\n"
                article += (
                    f"\n### {name} PlatformIO configuration\n\n"
                    f"[Download {name} for PlatformIO]({base}downloads/{name}-PlatformIO.zip)\n\n"
                    f"```ini\n{config(name)}```\n"
                )
        if slug == "api":
            article += (
                "\n## Public header\n\n```cpp\n"
                + (root / "src/Nostr.h").read_text()
                + "```\n"
            )
        files[slug + ".md"] = article
    for line in (root / "src/Nostr.h").read_text().splitlines():
        match = re.search(r"\b(?:bool|void|Subscription) (\w+)\(", line)
        if match:
            item = [match[1] + "()", "API reference", "api.html#public-header"]
            if item not in search:
                search.append(item)
    files["search-index.js"] = (
        "const sections = " + json.dumps(search, indent=2) + ";\n"
    )
    summary = (
        f"# Arduino Nostr\n\n> Arduino Nostr {version} for ESP32. "
        "Read public notes, publish events and exchange private messages.\n\n"
        "The v2 API replaces 0.2.x. Use Nostr::Client and call loop() frequently. "
        "Standard supports two active relays and an 8 KiB shared buffer. "
        "PSRAM supports three with 32 KiB each. Use disposable keys for experiments.\n"
    )
    brief = summary + "\n## Documentation\n\n"
    for slug, (title, _, description) in pages.items():
        brief += f"- [{title}]({base}{slug}.md) — {description}\n"
    files["llms.txt"] = (
        brief + "\n## Optional\n\n"
        f"- [Combined documentation]({base}llms-full.txt) — All guides, example code, PlatformIO settings and the public header.\n"
        f"- [Source repository]({repo}) — Arduino Nostr on GitHub.\n"
    )
    files["llms-full.txt"] = summary + "".join(
        "\n---\n\n" + files[slug + ".md"].rstrip() + "\n" for slug in pages
    )
    for name, text in files.items():
        if re.search(
            r"/Users/|-----BEGIN [^\n]*PRIVATE KEY|LAB_PASSWORD|LAB_SSID|\.local/lab\.h",
            text,
        ):
            raise ValueError(f"Local data found in {name}")
    return files, search


class CheckLinks(HTMLParser):
    def __init__(self):
        super().__init__()
        self.anchors = set()
        self.links = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if "id" in attrs:
            if attrs["id"] in self.anchors:
                raise ValueError(f"Duplicate id {attrs['id']}")
            self.anchors.add(attrs["id"])
        for attr in ("href", "src"):
            if attr in attrs:
                self.links.append(attrs[attr])


def check_links(files, search):
    # The deployment uploads the whole site directory, including unlinked files.
    obsolete = [
        path.relative_to(site).as_posix()
        for pattern in ("*.html", "*.md", "assets/soak-*")
        for path in site.glob(pattern)
        if path.relative_to(site).as_posix() not in files
    ]
    if obsolete:
        raise ValueError(f"Unexpected files in the Pages upload: {sorted(obsolete)}")
    parsed = {}
    for slug in pages:
        name = slug + ".html"
        parsed[name] = CheckLinks()
        parsed[name].feed(files[name])
    for _, _, href in search:
        target, anchor = href.split("#")
        if anchor not in parsed[target].anchors:
            raise ValueError(f"Missing search target {href}")
    for name, page in parsed.items():
        for href in page.links:
            url = urlsplit(href)
            if url.scheme == "https":
                continue
            target = url.path or name
            if target not in files and not (site / target).is_file():
                raise ValueError(f"Broken link in {name} to {href}")
            if url.fragment and url.fragment not in parsed[target].anchors:
                raise ValueError(f"Missing target in {name} for {href}")
    for name in ("llms.txt", "llms-full.txt"):
        for path in re.findall(r"\]\(" + re.escape(base) + r"([^#)]+)", files[name]):
            if path not in files and not (site / path).is_file():
                raise ValueError(f"Missing target in {name} for {path}")
    with ZipFile(downloads / arduino) as package:
        guides = {f"Nostr/{source}" for source in locations if source.startswith("docs/")}
        if {name for name in package.namelist() if name.startswith("Nostr/docs/")} != guides:
            raise ValueError("Arduino ZIP documentation differs from the public guides")
        for name, code in sketches.items():
            if code not in files["llms-full.txt"]:
                raise ValueError(f"Missing example {name}")
            if package.read(f"Nostr/examples/{name}/{name}.ino") != code.encode():
                raise ValueError(f"Package disagrees with {name}")
            with ZipFile(downloads / f"{name}-PlatformIO.zip") as project:
                if (
                    project.read(f"{name}/src/main.cpp")
                    != b"#include <Arduino.h>\n" + code.encode()
                ):
                    raise ValueError(f"PlatformIO project disagrees with {name}")
                if project.read(f"{name}/platformio.ini") != config(name).encode():
                    raise ValueError(f"PlatformIO settings disagree with {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true", help="Fail on stale rendered documentation"
    )
    args = parser.parse_args()
    build()
    for name, code in sketches.items():
        (downloads / f"{name}.ino").write_text(code)
    files, search = generate()
    check_links(files, search)
    for name, body in files.items():
        path = site / name
        if args.check:
            if not path.exists() or path.read_text() != body:
                raise SystemExit(f"Regenerate {path.name} with python3 tools/pages.py")
        else:
            path.write_text(body)
    print(f"Checked {len(pages)} pages and {len(sketches)} example projects")


if __name__ == "__main__":
    main()
