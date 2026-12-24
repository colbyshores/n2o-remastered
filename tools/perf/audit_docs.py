#!/usr/bin/env python3
"""Keeps AGENTS.md and README.md honest: what they cite must exist.

Checks `backticked` spans, fenced blocks and local links in both files:
  * a cited file or directory exists;
and in AGENTS.md only:
  * a cited n2o_/psx_ symbol or `name()` occurs in the source;
  * the "### ID — title" rule headings not tagged (review) are exactly gates.RULES.
It cannot check that a sentence is true -- only that it still points at something.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import gates

SEARCH = ("src", "tools", "psxrecomp/runtime", "psxrecomp/cmake", "psxrecomp/recompiler/include",
          "mods", "intro", "cmake", "decomp", "n2o_core", "n2o_linux", "n2o_3ds")
SEARCH_FILES = ("CMakeLists.txt", "game.toml", "codegen_setup.c")
TEXT_EXTS = {".c", ".h", ".py", ".sh", ".toml", ".cmake", ".txt"}
FILE_EXTS = TEXT_EXTS | {".json", ".md", ".pfx", ".glsl"}
# Cited on purpose though a fresh checkout does not have them.
NOT_IN_TREE = {"build-release/", "build-release/build.ninja", "generated/", "smoke-out/", "disc/", "disc/n2o.cue",
               "build-assets/", "build-linux/n2o", "build-3ds/n2o.3dsx", "build-3ds/n2o.cia",
               "build-3ds-hw/n2o.3dsx", "build-3ds-play/n2o.3dsx", "settings.json", "saves.json"}
NOT_IN_TREE_UNDER = ("tools/launcher/venv",)


def corpus_text(root: Path) -> str:
    paths = [root / f for f in SEARCH_FILES]
    for d in SEARCH:
        paths += [p for p in (root / d).rglob("*") if p.suffix in TEXT_EXTS or p.suffix == ".cpp"]
    return "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in paths
                     if p.is_file() and "venv" not in p.parts)


def doc_spans(doc: str) -> tuple[list[str], list[str]]:
    fences = re.findall(r"^```.*?\n(.*?)^```", doc, re.M | re.S)
    return re.findall(r"`([^`\n]+)`", re.sub(r"^```.*?^```", "", doc, flags=re.M | re.S)), fences


def path_problems(root: Path, name: str, doc: str) -> list[str]:
    spans, fences = doc_spans(doc)
    links = re.findall(r"\]\((?!https?:|#)([^)#\s]+)", doc)
    problems = []
    for word in sorted({w for chunk in spans + fences + links for w in chunk.split()}):
        token = word.strip(".,;:()")
        is_path = re.fullmatch(r"[\w.\-*]+(/[\w.\-*]+)*/?", token) and (
            "/" in token or Path(token).suffix in FILE_EXTS)
        if not is_path or token in NOT_IN_TREE or token.startswith(NOT_IN_TREE_UNDER):
            continue
        found = any(root.glob(token.rstrip("/")))
        if not found and "/" not in token:        # a bare file name may live anywhere we search
            found = any(next((root / d).rglob(token), None) for d in SEARCH)
        if not found:
            problems.append(f"{name}: cited path does not exist: {token}")
    return problems


def audit(root: Path) -> list[str]:
    doc = (root / "AGENTS.md").read_text(encoding="utf-8")
    problems = path_problems(root, "AGENTS.md", doc)
    problems += path_problems(root, "README.md", (root / "README.md").read_text(encoding="utf-8"))
    spans, _ = doc_spans(doc)

    source = corpus_text(root)
    symbols = set()
    for span in spans:
        symbols |= set(re.findall(r"(?<![\w./-])((?:n2o|psx|PSX|N2O)_\w+)(?![\w*/.])", span))
        symbols |= set(re.findall(r"\b([A-Za-z_]\w{3,})\(\)", span))
    for symbol in sorted(symbols):
        if not re.search(rf"\b{re.escape(symbol)}\b", source):
            problems.append(f"cited symbol does not occur in the source: {symbol}")

    headings = re.findall(r"^### ([A-Z]\d+) — (.*)$", doc, re.M)
    gated = {rule for rule, title in headings if "(review)" not in title}
    for rule in sorted(set(gates.RULES) - gated):
        problems.append(f"gates.py enforces {rule} but AGENTS.md has no rule heading for it")
    for rule in sorted(gated - set(gates.RULES)):
        problems.append(f"AGENTS.md states {rule} as gated but gates.py has no such rule")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=gates.REPO)
    problems = audit(ap.parse_args().root.resolve())
    for p in problems:
        print(p)
    print(f"{'FAIL' if problems else 'PASS'}: {len(problems)} problem(s) in AGENTS.md and README.md")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
