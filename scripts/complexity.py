#!/usr/bin/env python3
import argparse
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

try:
    import lizard
    import lizard_languages
except ModuleNotFoundError:
    import shutil
    exe = shutil.which("lizard")
    if exe:
        root = Path(exe).resolve().parents[1]
        for candidate in root.glob("lib/python*/site-packages"):
            sys.path.insert(0, str(candidate))
    import lizard
    import lizard_languages

MAX_CCN = 6
MAX_LENGTH = 40
MAX_DEPTH = 3
SECTION = re.compile(r"^diff --git .*$", re.M)
TARGET = re.compile(r"^\+\+\+ b/(.*)$", re.M)
HUNK = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", re.M)
DIFF = [
    "-c", "core.quotepath=off", "diff", "-U0", "-M", "--no-ext-diff",
    "--no-color", "--src-prefix=a/", "--dst-prefix=b/",
]
BLOOD_FN = re.compile(r"^\s*(?:pub\s+|priv\s+)?fn\s+([A-Za-z0-9_.]+)")
BRANCH_WORD = re.compile(r"\b(?:if|while|for|loop|catch)\b")
BRANCH_OP = re.compile(r"&&|\|\||\?\?")
CONTROL_OPEN = re.compile(r"\b(?:if|else|while|for|loop|match|try|catch)\b")
SKIP_DIRS = {".git", "out", "target", ".blood", "__pycache__", "lindeps", "macdeps"}


@dataclass
class FnMetrics:
    name: str
    start_line: int
    end_line: int
    cyclomatic_complexity: int
    length: int
    depth: int


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, text=True, check=True).stdout


def hunk_range(match):
    start = int(match.group(1))
    count = 1 if match.group(2) is None else int(match.group(2))
    if count == 0:
        return start, start + 1
    return start, start + count - 1


def section_ranges(section):
    target = TARGET.search(section)
    if target is None:
        return None
    return target.group(1).rstrip("\t"), [hunk_range(match) for match in HUNK.finditer(section)]


def changed_ranges(base):
    found = (section_ranges(section) for section in SECTION.split(git(*DIFF, base)))
    return dict(item for item in found if item is not None)


def ranges_lookup(base):
    if base is None:
        return lambda path: None
    ranges = changed_ranges(base)
    untracked = set(git("ls-files", "-o", "--exclude-standard").splitlines())
    return lambda path: None if path in untracked else ranges.get(path, [])


def is_touched(function, ranges):
    if ranges is None:
        return True
    return any(start <= function.end_line and function.start_line <= end for start, end in ranges)


def strip_blood_strings(line):
    out = []
    in_str = False
    i = 0
    while i < len(line):
        if in_str and line[i] == "\\":
            i += 2
            continue
        if line[i] == '"':
            in_str = not in_str
            out.append(" ")
        elif not in_str:
            out.append(line[i])
        i += 1
    return "".join(out)


def find_body_start(lines, idx):
    depth = 0
    for i in range(idx, len(lines)):
        clean = strip_blood_strings(lines[i])
        if "{" in clean and depth == 0:
            return i, clean.index("{")
        if ";" in clean and depth == 0:
            return None, 0
    return None, 0


def step_brace_depth(text, depth):
    for ch in text:
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return 0
    return depth


def find_body_end(lines, start_line, start_col):
    depth = 0
    for i in range(start_line, len(lines)):
        clean = strip_blood_strings(lines[i])
        segment = clean[start_col:] if i == start_line else clean
        depth = step_brace_depth(segment, depth)
        if depth == 0:
            return i
    return len(lines) - 1


def blood_branch_score(clean):
    score = len(BRANCH_WORD.findall(clean)) + len(BRANCH_OP.findall(clean))
    if "=>" in clean and not re.search(r"\{\s*(?:mut\s+|move\s+)?[A-Za-z0-9_, ()]+=>", clean):
        score += 1
    return score


def push_brace(stack, is_ctrl):
    stack.append(1 if is_ctrl and stack else 0)
    return sum(stack)


def step_depth_stack(clean, stack):
    is_ctrl = CONTROL_OPEN.search(clean) is not None
    peak = 0
    for ch in clean:
        if ch == "{":
            peak = max(peak, push_brace(stack, is_ctrl))
        elif ch == "}" and stack:
            stack.pop()
    return peak


def measure_blood_fn(lines, name, sig_line):
    body_line, body_col = find_body_start(lines, sig_line)
    if body_line is None:
        return None, sig_line + 1
    end_line = find_body_end(lines, body_line, body_col)
    ccn = 1
    max_depth = 0
    stack = []
    for i in range(body_line, end_line + 1):
        clean = strip_blood_strings(lines[i])
        max_depth = max(max_depth, step_depth_stack(clean, stack))
        if i > body_line:
            ccn += blood_branch_score(clean)
    return FnMetrics(name, sig_line + 1, end_line + 1, ccn, end_line - sig_line + 1, max_depth), end_line + 1


def analyze_blood_file(path):
    lines = Path(path).read_text(encoding="utf-8", errors="replace").splitlines()
    found = []
    i = 0
    while i < len(lines):
        match = BLOOD_FN.match(lines[i])
        if match:
            fn, i = measure_blood_fn(lines, match.group(1), i)
            if fn is not None:
                found.append(fn)
        else:
            i += 1
    return found


def walk_blood_dir(directory):
    return [p for p in directory.rglob("*.blood") if not SKIP_DIRS & set(p.parts)]


def blood_files(paths):
    out = []
    for raw in paths:
        p = Path(raw)
        if p.is_file() and p.suffix == ".blood":
            out.append(p)
        elif p.is_dir():
            out.extend(walk_blood_dir(p))
    return sorted(set(out))


def over_limit(fn):
    return fn.cyclomatic_complexity > MAX_CCN or fn.length > MAX_LENGTH or fn.depth > MAX_DEPTH


def describe(path, fn):
    return (
        f"✗ {path}:{fn.start_line} {fn.name}: "
        f"complexity {fn.cyclomatic_complexity} (max {MAX_CCN}), "
        f"{fn.length} lines (max {MAX_LENGTH}), "
        f"depth {fn.depth} (max {MAX_DEPTH})"
    )


def readable(path):
    return lizard_languages.get_reader_for(str(path)) is not None


def allowed_file(path):
    return path.is_file() and not SKIP_DIRS & set(path.parts) and readable(path)


def source_paths(path):
    if path.is_dir():
        return [str(q) for q in sorted(path.rglob("*")) if allowed_file(q)]
    return [str(path)] if readable(path) else []


def sources(paths):
    found = []
    for raw in paths:
        found.extend(source_paths(Path(raw)))
    return found


def lizard_violations(paths, ranges_for):
    found = []
    for info in lizard.analyze(sources(paths)):
        ranges = ranges_for(Path(info.filename).as_posix())
        for fn in info.function_list:
            m = FnMetrics(fn.name, fn.start_line, fn.end_line, fn.cyclomatic_complexity, fn.length, 0)
            if over_limit(m) and is_touched(m, ranges):
                found.append(describe(info.filename, m))
    return found


def blood_violations(paths, ranges_for):
    found = []
    for path in blood_files(paths):
        ranges = ranges_for(path.as_posix())
        for fn in analyze_blood_file(path):
            if over_limit(fn) and is_touched(fn, ranges):
                found.append(describe(path.as_posix(), fn))
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base")
    parser.add_argument("paths", nargs="*")
    args = parser.parse_args()
    ranges_for = ranges_lookup(args.base)
    found = lizard_violations(args.paths, ranges_for) + blood_violations(args.paths, ranges_for)
    for line in found:
        print(line)
    if not found:
        return 0
    print(
        f"complexity: {len(found)} function(s) over the limit in code this change touches. "
        "Split each along a decision, a transformation or an I/O boundary."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())
