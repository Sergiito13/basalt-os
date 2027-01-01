"""Check direct production includes from the repository root. No compiler required."""
from collections import Counter
from graphlib import CycleError, TopologicalSorter
import posixpath
import re
import sys

from cpp_sources import SUFFIXES, TOKENS, tracked


SHARED = {"core", "ui"}
MODULES = SHARED | {"firmware", "simulator"}
# Review additions against both C++17 toolchains before extending this list.
PORTABLE = set("""
algorithm array cmath cstddef cstdint cstdio cstdlib cstring ctime iterator limits new optional
string_view utility
""".split())
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include\b[ \t]*(?:"([^"\n]+)"|<([^>\n]+)>|(\S+))', re.M)


def includes(source):
    source = source.replace("\\\n", "")
    clean = TOKENS.sub(lambda m: " " if m[0].startswith("/") else m[0], source)
    for match in INCLUDE.finditer(clean):
        quoted, angled, macro = match.groups()
        yield (quoted or angled or macro).replace("\\", "/"), bool(macro)


def module(path):
    return path.split("/", 1)[0]


def resolve(files, origin, name):
    for directory in (posixpath.dirname(origin), "core/include", "ui/include", ""):
        candidate = posixpath.normpath(posixpath.join(directory, name))
        if candidate in files:
            return candidate
    return None


def audit(files):
    errors = []
    edges = Counter()
    graph = {}
    external = set()
    for path in sorted(files):
        owner = module(path)
        if owner not in MODULES:
            continue
        graph[path] = set()
        public = path.startswith(owner + "/include/")
        for name, macro in includes(files[path]):
            if macro:
                errors.append(f"{path}: nonliteral include {name}")
                continue
            target = resolve(files, path, name)
            if not target:
                if owner in SHARED and name not in PORTABLE and not (
                    owner == "ui" and not public and name == "teide_asset.hpp"
                ):
                    errors.append(f"{path}: unreviewed shared dependency {name}")
                external.add(name)
                continue
            other = module(target)
            graph[path].add(target)
            edges[owner, other] += 1
            if other != owner and (other not in SHARED or owner == "core"):
                errors.append(f"{path}: forbidden dependency on {target}")
            elif (owner != other or public) and not target.startswith(other + "/include/"):
                errors.append(f"{path}: private dependency on {target}")
    try:
        TopologicalSorter(graph).prepare()
    except CycleError as cycle:
        errors.append("include cycle: " + " -> ".join(cycle.args[1]))
    return errors, edges, external


def main():
    files = {path.as_posix(): path.read_text(encoding="utf-8-sig") for path in tracked()
             if path.suffix in SUFFIXES}
    missing = MODULES - {module(path) for path in files}
    if missing:
        sys.exit(f"Missing modules {sorted(missing)}. Run from repository root.")
    errors, edges, external = audit(files)
    for (owner, target), count in sorted(edges.items()):
        print(f"{owner} -> {target}: {count}")
    print("External / generated / unresolved:", " ".join(sorted(external)))
    if errors:
        sys.exit("\n".join(errors))


if __name__ == "__main__":
    main()
