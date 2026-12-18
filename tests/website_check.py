"""Build and validate the offline manual with the publication dependencies."""

import html
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/website"))
from build import DocumentLinks, NAVIGATION, validate_links


FORBIDDEN = {
    "user directory": r"\b[A-Z]:[/\\]+Users(?:[/\\]|\b)",
    "private or local address": (
        r"(?<![\d.])(?:10\.\d{1,3}|127\.\d{1,3}|169\.254|192\.168|"
        r"172\.(?:1[6-9]|2\d|3[01]))\.\d{1,3}\.\d{1,3}(?![\d.])"
        r"|\b(?:fe80|f[cd][0-9a-f]{2}):[0-9a-f:]+"
    ),
    "placeholder text": r"\bTODO\b|\blorem\b",
}


def script_ids():
    include = ROOT / "runtime/common/include/p2e"
    expected = set()
    for name in ("game.h", "query.h"):
        header = (include / name).read_text(encoding="utf-8")
        header = re.sub(r"/\*.*?\*/|//[^\n]*", "", header, flags=re.DOTALL)
        expected.update(re.findall(r"^#define\s+(P2E_EVENT_\w+)", header, re.MULTILINE))
        declarations = "\n".join(line for line in header.splitlines() if not line.startswith("#"))
        expected.update(re.findall(r"\b(p2e_\w+)\s*\(", declarations))
    expected.update({"p2e_hash", "p2e_look_rotation", "p2e_text_ink_bounds",
                     "p2e_world_raycast", "p2e_world_collide_sphere"})
    return expected


def main():
    for _, pages in NAVIGATION:
        for _, _, source in pages:
            if not (ROOT / source).is_file():
                raise SystemExit(f"Missing navigation source: {source}")

    with tempfile.TemporaryDirectory(prefix="mercury-site-check-") as scratch:
        output = Path(scratch) / "site"
        subprocess.run([sys.executable, str(ROOT / "tools/website/build.py"), str(output)], check=True)
        documents = {
            page.name: page.read_text(encoding="utf-8") for page in output.glob("*.html")
        }
        for name, content in documents.items():
            for label, pattern in FORBIDDEN.items():
                if re.search(pattern, html.unescape(content), re.IGNORECASE):
                    raise SystemExit(f"{name}: {label}")

        api = DocumentLinks(documents["scripting-reference.html"])
        missing = sorted(name for name in script_ids() if name.lower() not in api.ids)
        if missing:
            raise SystemExit("Scripting reference missing " + ", ".join(missing))

        search = documents["search.html"]
        index = json.loads(re.search(r'id="manual-search-index">(.*?)</script>', search).group(1))
        indexed = {target for _, target, _ in index}
        for _, pages in NAVIGATION:
            for page, _, _ in pages:
                if f"{page}.html" not in indexed:
                    raise SystemExit(f"{page}: absent from search")
        for target in indexed:
            page, _, anchor = target.partition("#")
            if page not in documents or (anchor and anchor not in DocumentLinks(documents[page]).ids):
                raise SystemExit(f"Search entry is broken: {target}")

        bad_page = output / "site-test-broken.html"
        bad_page.write_text("<a href='missing.html'>missing</a><img src='img/missing.png'>", encoding="utf-8")
        try:
            validate_links(output)
        except SystemExit as error:
            if any(target not in str(error) for target in ("missing.html", "img/missing.png")):
                raise
        else:
            raise SystemExit("The site builder accepted a broken link and image")
    print(f"Checked {len(documents)} pages, {len(index)} search entries and {len(script_ids())} API identifiers")


if __name__ == "__main__":
    main()
