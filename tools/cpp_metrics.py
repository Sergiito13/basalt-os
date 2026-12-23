"""Reproducible review candidates, never a build gate. Run from the repository root."""
import argparse
from collections import Counter, defaultdict
import re

from cpp_sources import SUFFIXES, TOKENS, tracked


FUNCTION = re.compile(
    r"(?P<name>[\w:~]+)\s*\((?P<args>[^;{}()]*(?:\([^;{}()]*\)[^;{}()]*)*)\)"
    r"\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?(?:final\s*)?$"
)
CLASS = re.compile(r"\b(?:class|struct)\s+(\w+)(?:\s+final)?(?:\s*:\s*[^;{}]+)?\s*$")
DECISION = re.compile(r"\b(?:if|for|while|case|catch)\b|&&|\|\||\?")


def definitions(source):
    code = TOKENS.sub(lambda m: re.sub(r"[^\n]", " ", m[0]), source)
    stack = []
    end = 0
    for token in re.finditer(r"[{};]", code):
        if token[0] == "{":
            prefix = code[end:token.start()]
            kind = CLASS.search(prefix) if not re.search(r"\benum\s+class\b", prefix) else None
            fn = FUNCTION.search(prefix)
            stack.append((end, kind, fn, token.end()))
        elif token[0] == "}" and stack:
            offset, kind, fn, start = stack.pop()
            if kind or (fn and fn["name"] not in {"if", "while", "for", "switch", "catch"}):
                line = code.count("\n", 0, offset + (kind or fn).start()) + 1
                length = code.count("\n", 0, token.end()) + 2 - line
                if kind:
                    yield "class", kind[1], line, length, 0, 0, 0
                else:
                    body = code[start:token.start()]
                    depth = peak = 0
                    for brace in re.findall("[{}]", body):
                        depth += 1 if brace == "{" else -1
                        peak = max(peak, depth)
                    args = fn["args"].strip()
                    params = args.count(",") + 1 if args and args != "void" else 0
                    yield "function", fn["name"], line, length, 1 + len(DECISION.findall(body)), peak, params
        end = token.end()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--details", action="store_true", help="list every file, estimate and duplicate")
    details = parser.parse_args().details
    paths = tracked()
    print("tracked", len(paths), Counter(p.parts[0] if len(p.parts) > 1 else "." for p in paths))
    files = defaultdict(list)
    windows = defaultdict(list)
    sizes = defaultdict(list)
    for path in paths:
        if path.suffix not in SUFFIXES:
            if details:
                print("other", path.as_posix())
            continue
        name = path.as_posix()
        source = path.read_text(encoding="utf-8-sig")
        lines = source.splitlines()
        group = path.parts[0]
        files[group, path.suffix].append((len(lines), name))
        if details:
            print("file", len(lines), name)
        if group not in {"core", "ui", "firmware", "simulator"}:
            continue
        metric = "header" if path.suffix.startswith(".h") else "source"
        sizes[metric].append((len(lines), name))
        for kind, symbol, line, length, decisions, depth, params in definitions(source):
            ref = f"{name}:{line} {symbol}"
            sizes[kind].append((length, ref))
            if kind == "function":
                for label, value in (("CC", decisions), ("depth", depth), ("params", params)):
                    sizes[label].append((value, ref))
            if details:
                print(kind, length, decisions, depth, params, ref)
        significant = [(n, s.strip()) for n, s in enumerate(lines, 1)
                       if s.strip() and not s.lstrip().startswith(("//", "#"))]
        for i in range(len(significant) - 7):
            key = tuple(s for _, s in significant[i:i + 8])
            windows[key].append((name, significant[i][0]))

    for group, items in sorted(files.items()):
        print(*group, len(items), sum(n for n, _ in items), max(items))
    for label, limit in (("source", 400), ("header", 250), ("class", 300), ("function", 50),
                         ("CC", 10), ("depth", 4), ("params", 5)):
        items = sizes[label]
        print(label, len(items), ">", limit, sum(n > limit for n, _ in items))
        print(*sorted(items, reverse=True)[:5], sep="\n")
    repeats = [refs for refs in windows.values() if len({file for file, _ in refs}) > 1]
    print("distinct cross-file repeat windows", len(repeats))
    pairs = Counter(tuple(sorted({file for file, _ in refs})) for refs in repeats)
    print(pairs.most_common(8))
    if details:
        for refs in repeats:
            print("repeat", refs)


if __name__ == "__main__":
    main()
