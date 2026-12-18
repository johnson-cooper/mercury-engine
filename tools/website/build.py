#!/usr/bin/env python3
"""Builds the project website: website/ plus the user documents in docs/.

    pip install markdown
    python tools/website/build.py [output folder, default _site]

Fails on a link or picture that would be broken on the published site.
"""
import html
import json
import pathlib
import re
import shutil
import sys
from html.parser import HTMLParser
from urllib.parse import unquote, urlsplit

import markdown
from script_reference import render as render_script_reference

ROOT = pathlib.Path(__file__).resolve().parents[2]
SITE = ROOT / "website"
REPOSITORY = "https://github.com/johnson-cooper/mercury-engine"

# Sidebar: heading, then (page name, title, source). Page names are the file names.
NAVIGATION = [
    ("Start here", [
        ("getting-started", "Get started", "docs/GETTING_STARTED.md"),
        ("editor-tour", "Tour of the editor", "website/pages/editor-tour.md"),
    ]),
    ("Editor manual", [
        ("editor-manual", "Editor manual", "website/pages/editor-manual.md"),
        ("scene-view", "Scene view controls", "website/pages/scene-view.md"),
        ("scene-prefab-authoring", "Scene and prefab authoring", "website/pages/scene-prefab-authoring.md"),
        ("collision-navigation", "Collision and navigation authoring", "website/pages/collision-navigation.md"),
        ("ui-and-fonts", "UI and fonts", "website/pages/ui-and-fonts.md"),
        ("input-and-pads", "Input mapping and pads", "website/pages/input-and-pads.md"),
        ("particles-effects", "Particles and effects", "website/pages/particles-effects.md"),
        ("cameras", "Cameras", "website/pages/cameras.md"),
    ]),
    ("Walkthroughs", [
        ("first-2d-game", "Your first 2D game", "website/pages/first-2d-game.md"),
        ("first-3d-level", "Your first 3D level", "website/pages/first-3d-level.md"),
        ("first-script", "Your first script", "website/pages/first-script.md"),
        ("complete-small-game", "Make a complete small game", "website/pages/complete-small-game.md"),
    ]),
    ("Sample games", [
        ("top-down", "Build on Lantern Keeper", "website/pages/top-down.md"),
        ("first-person", "Explore Relay Station", "website/pages/first-person.md"),
        ("arena", "Play and edit Foundry Circuit", "website/pages/arena.md"),
        ("racing", "Drive Sunspur Circuit", "website/pages/racing.md"),
        ("rpg", "Start The Quiet Bell", "website/pages/rpg.md"),
        ("benchmark-scenes", "Open the benchmark scenes", "website/pages/benchmark-scenes.md"),
    ]),
    ("Project walkthroughs", [
        ("model-animation", "Import and preview a skinned model", "website/pages/model-animation.md"),
        ("menu-hud", "Build a menu and HUD", "website/pages/menu-hud.md"),
        ("save-load", "Test save and load in Lantern Keeper", "website/pages/save-load.md"),
        ("sound-music", "Add a sound effect and scene music", "website/pages/sound-music.md"),
        ("import-assets", "Import your own assets", "website/pages/import-assets.md"),
        ("host-game", "Playtest and host a networked game", "website/pages/host-game.md"),
        ("debug-crash", "Read a crash report", "website/pages/debug-crash.md"),
        ("check-budgets", "Check your PS2 budgets", "website/pages/check-budgets.md"),
        ("play-on-console", "Play it on a PS2", "website/pages/play-on-console.md"),
    ]),
    ("Guides", [
        ("ai-enemies", "AI and enemies", "website/pages/ai-enemies.md"),
        ("dialogue-quests-inventory", "Dialogue, quests and inventory", "website/pages/dialogue-quests-inventory.md"),
        ("vehicles-tuning", "Vehicles tuning", "website/pages/vehicles-tuning.md"),
        ("streaming-big-levels", "Streaming and big levels", "website/pages/streaming-big-levels.md"),
        ("packaging-distribution", "Packaging and distribution", "website/pages/packaging-distribution.md"),
        ("upgrading", "Upgrading a project", "website/pages/upgrading.md"),
        ("profiling", "Performance profiling", "website/pages/profiling.md"),
        ("cookbook", "Gameplay cookbook", "website/pages/cookbook.md"),
        ("performance", "PS2 performance and memory", "website/pages/performance.md"),
        ("net-concepts", "Multiplayer for game makers", "website/pages/net-concepts.md"),
        ("tutorials", "Tutorials", "docs/TUTORIALS.md"),
        ("gameplay", "Gameplay programming", "docs/GAMEPLAY.md"),
        ("assets", "Assets", "docs/ASSET_PIPELINE.md"),
        ("audio", "Audio", "docs/AUDIO.md"),
        ("budgets", "PS2 budget tools", "docs/BUDGET_TOOLS.md"),
        ("extensions", "Extensions", "docs/EXTENSIONS.md"),
        ("platforms", "Desktop, emulator, console", "docs/PLATFORMS_AND_TIPS.md"),
        ("networking", "Multiplayer", "docs/MULTIPLAYER.md"),
        ("troubleshooting", "Troubleshooting", "website/pages/troubleshooting.md"),
        ("faq", "FAQ", "website/pages/faq.md"),
        ("glossary", "Glossary", "website/pages/glossary.md"),
    ]),
    ("Reference", [
        ("scripting-reference", "Native C scripting reference", "website/pages/scripting-reference.md"),
        ("scripting-examples", "Scripting examples by area", "website/pages/scripting-examples.md"),
        ("cooker-reference", "p2cook commands", "website/pages/cooker-reference.md"),
        ("project-formats", "Project, scene and PAK files", "website/pages/project-formats.md"),
        ("server-settings", "Dedicated server configuration", "website/pages/server-settings.md"),
        ("tool-environment", "Tool paths and environment variables", "website/pages/tool-environment.md"),
        ("hardware-validation", "Hardware validation", "docs/HARDWARE_VALIDATION.md"),
        ("crashes", "Crash reports", "docs/CRASH_DIAGNOSTICS.md"),
        ("architecture", "Architecture", "docs/ARCHITECTURE.md"),
        ("rendering", "Rendering", "docs/RENDERING_ARCHITECTURE.md"),
        ("memory", "Memory budgets", "docs/MEMORY_BUDGETS.md"),
        ("build-system", "Build system", "docs/BUILD_SYSTEM.md"),
        ("licensing", "Licensing", "docs/LICENSING.md"),
        ("development-status", "Development status", "DEVELOPMENT_STATUS.md"),
        ("benchmarks", "Benchmarks", "docs/BENCHMARKS.md"),
        ("genres", "Genre support", "docs/GENRE_SUPPORT.md"),
        ("known-issues", "Known issues", "KNOWN_ISSUES.md"),
        ("release-notes", "Release notes", "CHANGELOG.md"),
    ]),
]
PAGES = {source: name for _, pages in NAVIGATION for name, _, source in pages}
ORDER = [(name, title) for _, pages in NAVIGATION for name, title, _ in pages]


def slug(value, separator="-"):
    """Heading anchors the way GitHub makes them, so links work in both places."""
    return re.sub(r"[^\w\- ]", "", value.strip().lower()).replace(" ", separator)


def rewrite(target, source):
    """A link in a source document, as it has to read on the site."""
    if re.match(r"^(https?:|mailto:|#)", target) or target.startswith("img/"):
        return target
    path, _, anchor = target.partition("#")
    anchor = "#" + anchor if anchor else ""
    if path.endswith(".html"):
        return path + anchor
    resolved = ((ROOT / source).parent / path).resolve()
    if not resolved.exists():
        raise SystemExit(f"{source}: broken link {target}")
    relative = resolved.relative_to(ROOT).as_posix()
    if relative in PAGES:
        return PAGES[relative] + ".html" + anchor
    return f"{REPOSITORY}/blob/main/{relative}{anchor}"  # everything else is read on GitHub


def shell(title, body, here):
    def nav(page, text):
        current = ' class="here"' if page == here else ""
        return f'<a href="{page}.html"{current}>{text}</a>'

    top = "".join([nav("index", "Home"), nav("getting-started", "Get started"), nav("first-2d-game", "Walkthroughs"),
                   nav("editor-manual", "Manual"), nav("search", "Search"),
                   f'<a href="{REPOSITORY}/releases/latest">Download</a>',
                   f'<a href="{REPOSITORY}">GitHub</a>'])
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<meta name="description" content="Mercury Engine: a visual editor and native runtime for making PlayStation 2 homebrew games.">
<link rel="icon" type="image/png" href="img/favicon.png">
<link rel="stylesheet" href="style.css">
</head>
<body>
<div class="sky" aria-hidden="true"><i></i><i></i><i></i><i></i><i></i><i></i><i></i></div>
<header class="top"><a class="brand" href="index.html"><img src="img/favicon.png" alt=""><span>Mercury Engine</span></a><nav>{top}</nav></header>
{body}
<footer>Mercury Engine is an independent homebrew project. It is not affiliated with, endorsed by or sponsored by
Sony Interactive Entertainment. "PlayStation" is a trademark of its owner. No Sony software or BIOS is included.
<br><a href="{REPOSITORY}">Source on GitHub</a> &middot; <a href="licensing.html">Licensing</a></footer>
</body>
</html>
"""


def sidebar(here):
    out = []
    for heading, pages in NAVIGATION:
        out.append(f"<h4>{heading}</h4>")
        for name, title, _ in pages:
            current = ' class="here" aria-current="page"' if name == here else ""
            out.append(f'<a href="{name}.html"{current}>{title}</a>')
    return "".join(out)


def neighbors(here):
    position = next(i for i, (name, _) in enumerate(ORDER) if name == here)
    links = []
    for index, label in ((position - 1, "Previous"), (position + 1, "Next")):
        if 0 <= index < len(ORDER):
            name, title = ORDER[index]
            links.append(f'<a href="{name}.html"><small>{label}</small>{html.escape(title)}</a>')
    return '<nav class="neighbors" aria-label="Manual pages">' + "".join(links) + "</nav>"


def headings(tokens):
    for token in tokens:
        yield token
        yield from headings(token["children"])


def contents_box(tokens):
    sections = [token for token in headings(tokens) if token["level"] == 2]
    if len(sections) < 2:
        return ""
    items = "".join(
        f'<li><a href="#{html.escape(token["id"])}">{html.escape(token["name"])}</a></li>'
        for token in sections
    )
    return f'<nav class="contents" aria-label="On this page"><strong>On this page</strong><ul>{items}</ul></nav>'


class DocumentLinks(HTMLParser):
    def __init__(self, content):
        super().__init__()
        self.links = []
        self.ids = set()
        self.feed(content)

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key in ("href", "src") and value is not None:
                self.links.append(value)
            if key == "id":
                self.ids.add(value)


def validate_links(out):
    written = {p.name: DocumentLinks(p.read_text(encoding="utf-8")) for p in out.glob("*.html")}
    problems = []
    for page, document in written.items():
        for target in document.links:
            url = urlsplit(target)
            if url.scheme in ("https", "http", "mailto") or url.netloc:
                continue
            path = unquote(url.path) or page
            anchor = unquote(url.fragment)
            if not (out / path).is_file():
                problems.append(f"{page}: missing {target}")
            elif anchor and path in written and anchor not in written[path].ids:
                problems.append(f"{page}: no anchor {target}")
    if problems:
        raise SystemExit("\n".join(problems))
    return len(written)


def main():
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "_site")
    shutil.rmtree(out, ignore_errors=True)
    (out / "img").mkdir(parents=True)
    shutil.copy(SITE / "style.css", out / "style.css")
    shutil.copy(SITE / "search.js", out / "search.js")
    for picture in (SITE / "img").iterdir():
        shutil.copy(picture, out / "img" / picture.name)
    shutil.copy(ROOT / "branding" / "icon-512.png", out / "img" / "icon.png")
    shutil.copy(ROOT / "branding" / "icon-64.png", out / "img" / "favicon.png")

    home = (SITE / "home.html").read_text(encoding="utf-8")
    (out / "index.html").write_text(shell("Mercury Engine: make PS2 games", home, "index"), encoding="utf-8")
    index = [["Mercury Engine", "index.html", ""]]
    for source, name in PAGES.items():
        converter = markdown.Markdown(extensions=["tables", "fenced_code", "toc", "sane_lists"],
                                      extension_configs={"toc": {"slugify": slug}})
        contents = (ROOT / source).read_text(encoding="utf-8")
        if name == "scripting-reference":
            contents += "\n\n" + render_script_reference(ROOT)
        body = converter.convert(contents)
        body = re.sub(r'(href|src)="([^"]*)"', lambda m: f'{m[1]}="{html.escape(rewrite(html.unescape(m[2]), source))}"', body)
        title = dict(ORDER)[name]
        index.append([title, name + ".html", ""])
        for token in headings(converter.toc_tokens):
            label = html.unescape(token["name"])
            if token["level"] != 1 or label.casefold() != title.casefold():
                index.append([label, f'{name}.html#{token["id"]}', title])
        # Pictures open full size: on a phone they are too small to read in place.
        body = re.sub(r'<img [^>]*src="([^"]*)"[^>]*>', lambda m: f'<a href="{m[1]}">{m[0]}</a>', body)
        menu = f'<details class="menu"><summary>All pages</summary>{sidebar(name)}</details>'
        toc = contents_box(converter.toc_tokens)
        if toc:
            intro = "</p>" if re.match(r"<h1[^>]*>.*?</h1>\s*<p>", body, re.DOTALL) else "</h1>"
            body = body.replace(intro, intro + toc, 1)
        page = (f'<main class="doc">{menu}<aside>{sidebar(name)}</aside>'
                f'<article>{body}{neighbors(name)}</article></main>')
        (out / f"{name}.html").write_text(shell(f"{title} - Mercury Engine", page, name), encoding="utf-8")

    # Inline the JSON so search works when the manual is opened with file://.
    search_data = json.dumps(index, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    search = (SITE / "search.html").read_text(encoding="utf-8").replace("{{SEARCH_INDEX}}", search_data)
    (out / "search.html").write_text(shell("Search the manual - Mercury Engine", search, "search"), encoding="utf-8")
    print(f"{validate_links(out)} pages in {out}")


if __name__ == "__main__":
    main()
