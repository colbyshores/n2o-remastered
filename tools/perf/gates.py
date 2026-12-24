#!/usr/bin/env python3
"""Contract gates for the N2O mod plugins (src/mods/*.c). Rules: ../../AGENTS.md.

The analysis reads each file twice: preprocessed (so macro-generated functions
and address macros are visible) for structure, and raw for exemption pins,
@hotpath marks and name-based rules. It is a text screen, not a compiler: a
finding is real enough to look at, a clean run means "nothing it knows how to
see".

  gates.py                 check; exit 1 on any finding not in the baseline
  gates.py --list          also print the baselined findings
  gates.py --write-baseline   re-freeze the debt list (a reviewer's decision)
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import tomllib
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from datetime import date
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CC = os.environ.get("CC", "cc")
INCLUDES = ("psxrecomp/runtime/include", "psxrecomp/recompiler/include")
BASELINE = "tools/perf/contracts/hot_findings_baseline.txt"
CORPUS = "tools/perf/contracts/hotpath_corpus.json"
PIN_MAX_AGE_DAYS = 180
CORPUS_MAX_AGE_DAYS = 45
PIN_REACH_LINES = 12

# Every id here has a matching heading in AGENTS.md (audit_docs.py enforces it).
RULES = {
    "R1": "host FP environment changed",
    "R2": "guest accessor call in hot-loop code",
    "R3": "allocation or I/O in hot code",
    "T2": "guest-reading loop without a counted bound",
    "W1": "guest write without a residency guard",
    "W2": "code patch without a stock-word check",
    "W3": "instruction written with a data accessor",
    "W4": "code word rewritten without checking it differs",
    "N1": "host-driven guest write not inert in netplay",
    "N2": "host clock or randomness in a plugin",
    "M1": "mod feature not off by default",
    "M2": "manifest plugin id not registered",
    "M3": "hook address missing from game.toml",
    "B1": "build flags",
    "B2": "plugin does not compile warning-free",
    "F1": "double precision in the native port",
    "G1": "vertex shader output not written whole, once",
    "H0": "hot-path corpus integrity",
    "E0": "exemption integrity",
}

# Reviewed, permanent exceptions that need no source comment: (rule, file, function).
STANDING = {
    # Bounded by the NUL of the host string it compares against.
    ("T2", "n2o_intro_plugin.c", "n2o_guest_name_is"),
    # Acts only while s_in_eye, which only n2o_vr_frame's replay sets, and that
    # returns early in netplay.
    ("N1", "n2o_vr_plugin.c", "n2o_vr_eye_skip"),
}

KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "do", "else", "__attribute__"}
ACCESSOR_RE = re.compile(r"^psx_mod_(read|write)_(byte|half|word|code_word)$")
HOT_BANNED = {
    "malloc", "calloc", "realloc", "free", "fopen", "fread", "fwrite", "fclose",
    "printf", "fprintf", "puts", "psx_mod_read_disc_file", "psx_mod_option_value",
    "psx_mod_current_resource_bytes", "psx_mod_alloc_guest_memory",
}
FP_ENV_RE = re.compile(
    r"\b(_MM_SET_FLUSH_ZERO_MODE|_MM_SET_DENORMALS_ZERO_MODE|_MM_SET_ROUNDING_MODE|"
    r"_mm_setcsr|__builtin_ia32_ldmxcsr|fesetround|fesetenv|feenableexcept|fedisableexcept|"
    r"ldmxcsr|msr\s+fpcr)\b")
HOST_CLOCK_RE = re.compile(
    r"\b(time|clock|clock_gettime|gettimeofday|timespec_get|rand|random|drand48|"
    r"SDL_GetTicks|SDL_GetTicksNS|SDL_GetPerformanceCounter)\s*\(")
HOST_INPUT_RE = re.compile(
    r"\bpsx_mod_(register_pcm_plugin|register_cd_pcm_plugin|openxr_\w+|render_view\w*|render_stereo)\b")
CPU_WRITE_RE = re.compile(r"\bcpu->(gte_ctrl|gte_data|gpr|pc|hi|lo)\b(\[[^\]]*\])?\s*(\|=|&=|\+=|-=|\^=|=(?!=))")
PORT_TREES = ("n2o_core", "n2o_linux", "n2o_3ds")
DOUBLE_RE = re.compile(
    r"\bdouble\b"
    r"|(?<![\w.])(?:\d+\.\d*|\.\d+)(?:[eE][+-]?\d+)?(?![\w.])|(?<![\w.])\d+[eE][+-]?\d+(?![\w.])"
    r"|\b(?:sin|cos|tan|asin|acos|atan|atan2|sqrt|pow|exp|log|floor|ceil|round|fmod|fabs|hypot)\s*(?=\()")
BANNED_FLAGS = ("-ffast-math", "-Ofast", "-funsafe-math-optimizations", "-ffinite-math-only",
                "-ffp-contract=fast")
PIN_RE = re.compile(
    r"/\*\s*@perf-exempt\s+(?P<rules>[A-Z]\d+(?:\s*,\s*[A-Z]\d+)*)\s+—\s+(?P<reason>.+?)\.\s*"
    r"measured\s+(?P<measured>.+?)\.\s*Verified\s+(?P<date>\d{4}-\d{2}-\d{2})\.\s*\*/", re.S)


@dataclass(frozen=True)
class Finding:
    rule: str
    file: str
    line: int
    symbol: str
    detail: str

    @property
    def key(self) -> str:          # no line number: moving code does not re-key debt
        return f"{self.rule}|{self.file}|{self.symbol}|{self.detail}"

    def show(self) -> str:
        return f"{self.rule} {self.file}:{self.line} {self.symbol}: {RULES[self.rule]} -- {self.detail}"


def blank_literals(code: str) -> str:
    """Same length, string/char contents replaced by spaces."""
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: m[0][0] + " " * (len(m[0]) - 2) + m[0][0], code)


def blank_comments(code: str) -> str:
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"',
                  lambda m: m[0] if m[0][0] == '"' else re.sub(r"[^\n]", " ", m[0]), code, flags=re.S)


def matching(text: str, start: int) -> int:
    """Index of the bracket closing the one at `start`."""
    pairs = {"(": ")", "{": "}", "[": "]"}
    opener, closer, depth = text[start], pairs[text[start]], 0
    for i in range(start, len(text)):
        depth += (text[i] == opener) - (text[i] == closer)
        if depth == 0:
            return i
    return len(text) - 1


def split_args(text: str) -> list[str]:
    out, depth, cur = [], 0, ""
    for ch in text:
        depth += (ch in "([{") - (ch in ")]}")
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    return out + [cur.strip()]


def calls(text: str) -> list[tuple[str, int]]:
    return [(m[1], m.start()) for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", text) if m[1] not in KEYWORDS]


@dataclass
class Loop:
    start: int      # offsets inside the function body
    end: int
    condition: str


def loops(body: str) -> list[Loop]:
    out = []
    for m in re.finditer(r"\b(for|while|do)\b", body):
        i = m.end()
        condition = ""
        if m[1] != "do":
            p = body.find("(", i)
            q = matching(body, p)
            head = body[p + 1:q]
            condition = (head.split(";") + ["", ""])[1] if m[1] == "for" else head
            i = q + 1
        while i < len(body) and body[i].isspace():
            i += 1
        depth, j = 0, i
        while j < len(body):                      # one statement or one brace block
            depth += (body[j] in "({") - (body[j] in ")}")
            if depth == 0 and body[j] in ";}":
                break
            j += 1
        if m[1] == "do":
            w = re.compile(r"\s*while\s*\(").match(body, j + 1)
            if w:
                condition = body[w.end():matching(body, w.end() - 1)]
        out.append(Loop(m.start(), j + 1, condition.strip()))
    return out


@dataclass
class Func:
    name: str
    line: int
    offset: int     # offset of the body's "{" in Source.code
    body: str       # literals blanked


class Source:
    def __init__(self, root: Path, path: Path):
        self.name = path.name
        self.raw = path.read_text(encoding="utf-8")
        self.raw_code = blank_comments(self.raw)
        self.code = self._preprocess(root, path)
        self.blank = blank_literals(self.code)
        self.funcs = {f.name: f for f in self._functions()}

    def _preprocess(self, root: Path, path: Path) -> str:
        cmd = [CC, "-E", "-std=gnu17", "-DNDEBUG", *(f"-I{root / d}" for d in INCLUDES), str(path)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"preprocessing {path} failed:\n{r.stderr}")
        lines: dict[int, str] = {}
        current, number, target = False, 0, os.path.realpath(path)
        for text in r.stdout.splitlines():
            marker = re.match(r'^# (\d+) "(.*)"', text)
            if marker:
                number, current = int(marker[1]), os.path.realpath(marker[2]) == target
                continue
            if current:
                lines[number] = lines.get(number, "") + text
            number += 1
        return "\n".join(lines.get(i, "") for i in range(1, max(lines, default=0) + 1))

    def line_of(self, offset: int) -> int:
        return self.code.count("\n", 0, offset) + 1

    def _functions(self):
        i, head_start = 0, 0
        while i < len(self.blank):
            ch = self.blank[i]
            if ch == ";":
                head_start = i + 1
            elif ch == "{":
                end = matching(self.blank, i)
                head = self.blank[head_start:i].rstrip()
                if head.endswith(")") and "=" not in head:
                    depth = 0
                    for p in range(len(head) - 1, -1, -1):
                        depth += (head[p] == ")") - (head[p] == "(")
                        if depth == 0:
                            break
                    name = re.search(r"([A-Za-z_]\w*)\s*$", head[:p])
                    if name:
                        first = head_start + len(self.blank[head_start:i]) - len(self.blank[head_start:i].lstrip())
                        yield Func(name[1], self.line_of(first), i, self.blank[i:end + 1])
                    head_start = end + 1
                i = end
            i += 1

    def reach(self, name: str) -> set[str]:
        """`name` plus every local function it calls, transitively."""
        seen, todo = set(), [name]
        while todo:
            n = todo.pop()
            if n in self.funcs and n not in seen:
                seen.add(n)
                todo += [c for c, _ in calls(self.funcs[n].body)]
        return seen

    def registrations(self) -> list[tuple[str, list[str], int]]:
        out = []
        for m in re.finditer(r"\bpsx_mod_register_(\w+?)(?:_plugin)?\s*\(", self.blank):
            p = m.end() - 1
            q = matching(self.blank, p)
            args = split_args(self.code[p + 1:q])
            if args[0].startswith('"'):
                out.append((m[1], args, self.line_of(m.start())))
        return out


class Audit:
    def __init__(self, root: Path, build_dir: Path | None, compile_check: bool):
        self.root = root
        self.findings: list[Finding] = []
        self.notes: list[str] = []
        self.paths = sorted((root / "src/mods").glob("*.c"))
        if not self.paths:
            raise SystemExit(f"no plugin sources under {root / 'src/mods'}")
        with ThreadPoolExecutor(4) as pool:
            self.sources = list(pool.map(lambda p: Source(root, p), self.paths))
        self.hot_rules()
        for s in self.sources:
            self.file_rules(s)
            self.write_rules(s)
            self.netplay_rules(s)
        self.mod_rules()
        self.port_rules()
        self.build_rules(build_dir or root / "build-release")
        if compile_check:
            self.warning_rules()
        self.apply_pins()

    def add(self, rule, file, line, symbol, detail):
        self.findings.append(Finding(rule, file, line, symbol, detail))

    # -- hot path ------------------------------------------------------------
    def hot_rules(self):
        corpus = json.loads((self.root / CORPUS).read_text(encoding="utf-8"))
        by_name = {s.name: s for s in self.sources}
        hot: dict[str, set[str]] = {n: set() for n in by_name}
        for entry in corpus["seed"]:
            source = by_name.get(entry["file"])
            for symbol in entry["symbols"]:
                if source is None or symbol not in source.funcs:
                    self.add("H0", entry["file"], 0, symbol, "corpus names a function that does not exist")
                else:
                    hot[source.name].add(symbol)
        if corpus["provisional"]:
            self.notes.append("hot corpus is a PROVISIONAL static seed, not a profile")
        else:
            age = (date.today() - date.fromisoformat(corpus["captured"])).days
            if age > CORPUS_MAX_AGE_DAYS:
                self.add("H0", "hotpath_corpus.json", 0, "-", f"capture is older than {CORPUS_MAX_AGE_DAYS} days")
        for s in self.sources:
            raw_lines = s.raw.splitlines()
            for f in s.funcs.values():
                if any("@hotpath" in l for l in raw_lines[max(0, f.line - 4):f.line]):
                    hot[s.name].add(f.name)
            self.hot_file(s, hot[s.name])

    def hot_file(self, s: Source, hot: set[str]):
        # Anything a hot loop calls is loop code in full.
        looped: set[str] = set()
        for name in hot:
            f = s.funcs[name]
            for loop in loops(f.body):
                for callee, _ in calls(f.body[loop.start:loop.end]):
                    looped |= s.reach(callee)
        for name in hot | looped:
            f = s.funcs[name]
            spans = [(0, len(f.body))] if name in looped else [(l.start, l.end) for l in loops(f.body)]
            for callee, at in calls(f.body):
                line = s.line_of(f.offset + at)
                if ACCESSOR_RE.match(callee) and any(a <= at < b for a, b in spans):
                    self.add("R2", s.name, line, name, callee)
                if callee in HOT_BANNED:
                    self.add("R3", s.name, line, name, callee)

    # -- whole-file rules ----------------------------------------------------
    def file_rules(self, s: Source):
        for rule, pattern in (("R1", FP_ENV_RE), ("N2", HOST_CLOCK_RE)):
            for m in pattern.finditer(s.raw_code):
                self.add(rule, s.name, s.raw_code.count("\n", 0, m.start()) + 1, "-", m[1])
        for f in s.funcs.values():
            for loop in loops(f.body):
                body = f.body[loop.start:loop.end]
                if any(c.startswith("psx_mod_read_") for c, _ in calls(body)) and "<" not in loop.condition:
                    self.add("T2", s.name, s.line_of(f.offset + loop.start), f.name,
                             f"condition '{loop.condition or '(none)'}'")

    # -- guest writes --------------------------------------------------------
    def write_rules(self, s: Source):
        for kind, args, line in s.registrations():
            if kind == "vblank":
                callee = args[-1]
                text = " ".join(s.funcs[n].body for n in s.reach(callee))
                if (re.search(r"\bpsx_mod_write_", text)
                        and not ("psx_mod_game_started" in text and "psx_mod_read_word" in text)):
                    self.add("W1", s.name, line, callee, "vblank callback writes guest memory unguarded")
            if kind == "function_override":
                if len(args) < 5 or args[3] in ("0", "NULL", "((void *)0)") or args[4] == "0":
                    self.add("W1", s.name, line, args[2], "function override has no expected_words guard")
        for f in s.funcs.values():
            for m in re.finditer(r"\bpsx_mod_write_code_word\s*\(", f.body):
                p = m.end() - 1
                value = split_args(f.body[p + 1:matching(f.body, p)])[-1]
                line = s.line_of(f.offset + m.start())
                if not re.search(r"psx_mod_read_word\s*\([^;{]*?==", f.body):
                    self.add("W2", s.name, line, f.name, f"writes {value}")
                v = re.escape(value)
                if not re.search(rf"!=\s*{v}(?![\w.])|(?<![\w.]){v}\s*!=", f.body):
                    self.add("W4", s.name, line, f.name, f"writes {value}")
        for m in re.finditer(r"\bpsx_mod_write_(?:byte|half|word)\s*\(\s*(\w*_INSN\w*)", s.raw_code):
            self.add("W3", s.name, s.raw_code.count("\n", 0, m.start()) + 1, "-", m[1])

    # -- netplay -------------------------------------------------------------
    def netplay_rules(self, s: Source):
        if not HOST_INPUT_RE.search(s.blank):
            return
        for kind, args, line in s.registrations():
            if kind not in ("vblank", "function_entry", "function_filter"):
                continue
            callee = args[-1]
            if callee not in s.funcs:
                continue
            text = " ".join(s.funcs[n].body for n in s.reach(callee))
            writes = (re.search(r"\bpsx_mod_(write_\w+|call_guest|render_stereo)\s*\(", text)
                      or CPU_WRITE_RE.search(text))
            if writes and "psx_netplay_active" not in s.funcs[callee].body:
                self.add("N1", s.name, line, callee, "no psx_netplay_active() check")

    # -- mod packages and hooks ----------------------------------------------
    def mod_rules(self):
        registered = set()
        game = tomllib.loads((self.root / "game.toml").read_text(encoding="utf-8"))
        listed = {int(a, 0) & 0x1FFFFFFF for a in game["recompiler"]["mod_function_entry_funcs"]}
        for s in self.sources:
            for kind, args, line in s.registrations():
                registered.add(args[0].strip('"').replace('" "', "").split(":")[0])
                if kind not in ("function_entry", "function_filter"):
                    continue
                expr = args[1]
                array = re.match(r"(\w+)\s*\[", expr)
                if array:
                    init = re.search(rf"\b{array[1]}\s*\[[^\]]*\]\s*=\s*\{{([^}}]*)\}}", s.code)
                    expr = init[1] if init else ""
                addresses = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", expr)]
                if not addresses:
                    self.add("M3", s.name, line, args[2], f"cannot resolve address '{args[1]}'")
                for a in addresses:
                    if a & 0x1FFFFFFF not in listed:
                        self.add("M3", s.name, line, args[2], f"0x{a:08X} not in mod_function_entry_funcs")
        for manifest in sorted((self.root / "mods/preloaded/packages").glob("*/*/manifest.toml")):
            data = tomllib.loads(manifest.read_text(encoding="utf-8"))
            rel = manifest.relative_to(self.root).as_posix()
            for feature in data.get("feature", []):
                if feature.get("default_enabled") is not False:
                    self.add("M1", rel, 0, feature["id"], "default_enabled must be false")
            for plugin in data.get("plugin", []):
                if plugin["id"] not in registered:
                    self.add("M2", rel, 0, plugin["id"], "no src/mods registration")

    # -- native port ---------------------------------------------------------
    def port_rules(self):
        """The port is float-only (SPEC.md section 4.1). Quiet until its trees exist."""
        for tree in PORT_TREES:
            for path in sorted((self.root / tree).rglob("*.[ch]")):
                rel = path.relative_to(self.root).as_posix()
                if "third_party" in rel:
                    continue
                code = blank_literals(blank_comments(path.read_text(encoding="utf-8")))
                for m in DOUBLE_RE.finditer(code):
                    self.add("F1", rel, code.count("\n", 0, m.start()) + 1, "-", m[0].strip())
            for path in sorted((self.root / tree).rglob("*.v.pica")):
                self.shader_outputs(path)

    def shader_outputs(self, path: Path):
        """An Old 3DS hung on its first frame because two lanes of one output were never written."""
        code = re.sub(r";[^\n]*", "", path.read_text(encoding="utf-8"))
        for name in re.findall(r"^\s*\.out\s+([A-Za-z_]\w*)", code, re.M):
            writes = re.findall(rf"^\s*\w+\s+{name}(?:\.([xyzw]+))?\s*,", code, re.M)
            lanes = "".join(w or "xyzw" for w in writes)
            if sorted(lanes) != sorted("xyzw"):
                self.add("G1", path.relative_to(self.root).as_posix(), 0, name,
                         f"lanes written: {lanes or 'none'}; want each of xyzw once")

    # -- build ---------------------------------------------------------------
    def build_rules(self, build_dir: Path):
        runtime = self.root / "psxrecomp/runtime/runtime.cmake"
        files = [self.root / "CMakeLists.txt", self.root / "tools/build.sh", runtime,
                 *sorted((self.root / "cmake").glob("*.cmake"))]
        for path in files:
            text = re.sub(r"(?m)#.*$", "", path.read_text(encoding="utf-8"))
            for flag in BANNED_FLAGS:
                if flag in text:
                    self.add("B1", path.name, 0, "-", f"banned flag {flag}")
        if "-ffp-contract=off" not in re.sub(r"(?m)#.*$", "", runtime.read_text(encoding="utf-8")):
            self.add("B1", runtime.name, 0, "-", "-ffp-contract=off is gone")
        ninja = build_dir / "build.ninja"
        if not ninja.is_file():
            self.notes.append(f"effective flags NOT verified: no configured build at {build_dir}")
            return
        text = ninja.read_text(encoding="utf-8", errors="replace")
        for path in self.paths:
            block = re.search(rf"^build \S*src/mods/{re.escape(path.name)}\.o(?:bj)?:.*\n((?:  .*\n)*)",
                              text, re.M)
            flags = re.search(r"^  FLAGS = (.*)$", block[1], re.M) if block else None
            words = flags[1].split() if flags else []
            if "-ffp-contract=off" not in words or set(words) & set(BANNED_FLAGS):
                self.add("B1", path.name, 0, "-", f"effective flags wrong or missing: {' '.join(words) or 'none'}")
        self.notes.append(f"effective flags read from {ninja}")

    def warning_rules(self):
        def compile_one(path: Path):
            cmd = [CC, "-std=gnu17", "-O3", "-DNDEBUG", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror",
                   *(f"-I{self.root / d}" for d in INCLUDES), "-c", str(path), "-o", f"{tmp}/{path.name}.o"]
            return path, subprocess.run(cmd, capture_output=True, text=True)

        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(4) as pool:
            for path, r in pool.map(compile_one, self.paths):
                if r.returncode:
                    first = next((l for l in r.stderr.splitlines() if "error" in l), "compile failed")
                    self.add("B2", path.name, 0, "-", first.split("error:")[-1].strip())

    # -- exemptions ------------------------------------------------------------
    def apply_pins(self):
        pins, extra = {}, []
        for s in self.sources:
            good = list(PIN_RE.finditer(s.raw))
            for m in re.finditer(r"@perf-exempt", s.raw):
                if not any(g.start() <= m.start() < g.end() for g in good):
                    line = s.raw.count("\n", 0, m.start()) + 1
                    extra.append(Finding("E0", s.name, line, "-", "malformed @perf-exempt"))
            for g in good:
                line = s.raw.count("\n", 0, g.end()) + 1
                rules = {r.strip() for r in g["rules"].split(",")}
                if (date.today() - date.fromisoformat(g["date"])).days > PIN_MAX_AGE_DAYS:
                    extra.append(Finding("E0", s.name, line, "-", f"pin verified {g['date']} has expired"))
                else:
                    pins.setdefault(s.name, []).append((line, rules))

        def exempt(f: Finding) -> bool:
            return (f.rule, f.file, f.symbol) in STANDING or any(
                f.rule in rules and line <= f.line <= line + PIN_REACH_LINES
                for line, rules in pins.get(f.file, []))

        self.findings = [f for f in self.findings if not exempt(f)] + extra


def read_baseline(path: Path) -> Counter:
    out: Counter = Counter()
    if path.is_file():
        for line in path.read_text(encoding="utf-8").splitlines():
            if line and not line.startswith("#"):
                key, _, count = line.rpartition("|")
                out[key] += int(count)
    return out


def compare(findings: list[Finding], baseline: Counter):
    """(new findings, baselined findings, baseline keys that no longer occur)."""
    left = Counter(baseline)
    new, old = [], []
    for f in findings:
        if left[f.key] > 0:
            left[f.key] -= 1
            old.append(f)
        else:
            new.append(f)
    return new, old, +left


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=REPO)
    ap.add_argument("--build-dir", type=Path, help="configured build for B1 (default: build-release)")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--write-baseline", action="store_true")
    a = ap.parse_args()
    root = a.root.resolve()
    audit = Audit(root, a.build_dir, compile_check=True)
    path = root / BASELINE
    if a.write_baseline:
        counts = Counter(f.key for f in audit.findings)
        path.write_text("# Adoption debt. Shrink only. rule|file|function|detail|count\n"
                        + "".join(f"{k}|{n}\n" for k, n in sorted(counts.items())), encoding="utf-8")
        print(f"wrote {path} ({sum(counts.values())} findings)")
        return 0
    new, old, stale = compare(audit.findings, read_baseline(path))
    for note in audit.notes:
        print(f"note: {note}")
    for f in new:
        print(f"NEW   {f.show()}")
    for key, n in sorted(stale.items()):
        print(f"STALE {key} x{n}: fixed or moved; remove it from the baseline")
    if a.list:
        for f in old:
            print(f"debt  {f.show()}")
    by_rule = ", ".join(f"{r}={n}" for r, n in sorted(Counter(f.rule for f in old).items()))
    verdict = "FAIL" if new or stale else "PASS"
    print(f"{verdict}: {len(new)} new, {len(stale)} stale, {len(old)} baselined ({by_rule or 'none'})")
    return 1 if new or stale else 0


if __name__ == "__main__":
    sys.exit(main())
