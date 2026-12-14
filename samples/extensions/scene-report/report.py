"""Sample Mercury Engine extension. What it prints appears in the editor's console."""
import collections
import hashlib
import json
import pathlib
import sys


def scene(path):
    data = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    entities = data.get("entities", [])
    print(f"{data.get('name', '?')}: {len(entities)} entities")
    components = collections.Counter(c for e in entities for c in e.get("components", {}))
    for name, count in components.most_common():
        print(f"{count:5d} {name}")


def checksums(path):
    target = pathlib.Path(path)
    if target.is_dir():
        files = sorted(p for p in target.iterdir() if p.is_file() and p.name != "SHA256SUMS.txt")
        listing = target / "SHA256SUMS.txt"
    else:
        files, listing = [target], target.with_name(target.name + ".sha256")
    lines = [f"{hashlib.sha256(f.read_bytes()).hexdigest()}  {f.name}\n" for f in files]
    listing.write_text("".join(lines), encoding="utf-8")
    print(f"Wrote {listing}")


if __name__ == "__main__":
    {"scene": scene, "checksums": checksums}[sys.argv[1]](sys.argv[2])
