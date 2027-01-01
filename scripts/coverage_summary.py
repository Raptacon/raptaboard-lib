#!/usr/bin/env python3
"""Write a Markdown report of how much of the library the tests run.

Usage: python3 scripts/coverage_summary.py <folder> [<folder of main's>]

A folder has python.json (pytest-cov's JSON report), java.xml (JaCoCo's XML report) and cpp.json (gcovr's JSON summary).
With main's, the report also shows the change. CI puts it in the job summary and in one comment on the pull request.

These environment variables say what was measured, and are left out if missing:
  COV_COMMIT    the commit (full SHA)
  COV_REPO_URL  the repository's page
  COV_RUN_URL   the CI run's page

Written by Claude, after raptaboard's script of the same name.
"""

import datetime
import json
import os
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

# CI finds the comment to update by this.
MARKER = "<!-- raptaboard-lib-coverage -->"

Count = tuple[int, int]
"""Covered, and how many there are."""

Files = dict[str, tuple[Count, Count]]
"""Each file's lines and branches."""


def read_python(path: Path) -> Files:
    found = {}
    for name, file in json.loads(path.read_text())["files"].items():
        s = file["summary"]
        lines, branches = (s["covered_lines"], s["num_statements"]), (s["covered_branches"], s["num_branches"])
        found[name.replace("\\", "/")] = (lines, branches)
    return found


def read_java(path: Path) -> Files:
    found = {}
    for package in ET.parse(path).getroot().iter("package"):
        for file in package.iter("sourcefile"):
            counts = {c.get("type"): (int(c.get("covered")), int(c.get("missed"))) for c in file.findall("counter")}
            lines, branches = (counts.get(kind, (0, 0)) for kind in ("LINE", "BRANCH"))
            # An interface with no code has no lines.
            if sum(lines):
                name = f"{package.get('name')}/{file.get('name')}"
                found[name] = ((lines[0], sum(lines)), (branches[0], sum(branches)))
    return found


def read_cpp(path: Path) -> Files:
    found = {}
    for file in json.loads(path.read_text())["files"]:
        lines, branches = ((file[f"{kind}_covered"], file[f"{kind}_total"]) for kind in ("line", "branch"))
        if lines[1]:
            found[file["filename"].removeprefix("src/main/native/")] = (lines, branches)
    return found


def read(folder: Path) -> dict[str, Files]:
    """Every language's files. One without a report is left out."""
    readers = {
        "Python": ("python.json", read_python),
        "Java": ("java.xml", read_java),
        "C++": ("cpp.json", read_cpp),
    }
    return {language: load(folder / name) for language, (name, load) in readers.items() if (folder / name).is_file()}


def total(files: Files, which: int) -> Count:
    counts = [file[which] for file in files.values()]
    return sum(c for c, _ in counts), sum(n for _, n in counts)


def show(count: Count) -> str:
    covered, of = count
    return f"{100 * covered / of:.1f}% ({covered}/{of})" if of else "–"


def change(now: Count, before: Count | None) -> str:
    if before is None or not before[1] or not now[1]:
        return "new"
    difference = 100 * now[0] / now[1] - 100 * before[0] / before[1]
    return "±0.0" if abs(difference) < 0.05 else f"{difference:+.1f}"


def measured(when: datetime.datetime) -> str:
    line, commit, repo = "Measured", os.environ.get("COV_COMMIT"), os.environ.get("COV_REPO_URL")
    if commit:
        line += f" commit [`{commit[:7]}`]({repo}/commit/{commit})" if repo else f" commit `{commit[:7]}`"
    line += f" at {when:%Y-%m-%d %H:%M} UTC"
    if run := os.environ.get("COV_RUN_URL"):
        line += f" ([CI run and full report]({run}))"
    return line + "."


def report(now: dict[str, Files], main: dict[str, Files], when: datetime.datetime) -> str:
    out = [MARKER, "## Coverage", "", measured(when), ""]
    out += ["| Language | Lines | Branches | Lines against main |", "| --- | --- | --- | --- |"]
    for language, files in now.items():
        before = total(main[language], 0) if language in main else None
        lines = total(files, 0)
        out.append(f"| {language} | {show(lines)} | {show(total(files, 1))} | {change(lines, before)} |")
    out += ["", "<details><summary>By file, the least covered first</summary>", ""]
    out += ["| File | Lines | Branches | Lines against main |", "| --- | --- | --- | --- |"]
    each = [
        (name, file, main.get(language, {}).get(name))
        for language, files in now.items()
        for name, file in files.items()
    ]
    for name, (lines, branches), before in sorted(each, key=lambda f: (f[1][0][0] / max(1, f[1][0][1]), f[0])):
        out.append(f"| `{name}` | {show(lines)} | {show(branches)} | {change(lines, before and before[0])} |")
    out += ["", "</details>", "", "Nothing fails on a low number: it shows what no test runs."]
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    found = read(Path(sys.argv[1]))
    if not found:
        sys.exit(f"{sys.argv[1]} has no coverage reports.")
    main = read(Path(sys.argv[2])) if len(sys.argv) == 3 else {}
    sys.stdout.write(report(found, main, datetime.datetime.now(datetime.timezone.utc)))
