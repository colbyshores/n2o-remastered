#!/usr/bin/env python3
"""Plants one violation per rule in a throwaway copy of the tree and requires the gates to see it."""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import audit_docs
import gates

GAMEPLAY = "src/mods/n2o_gameplay_plugin.c"
REACTIVE = "src/mods/n2o_reactive_plugin.c"
TUBES = "src/mods/n2o_tubes_plugin.c"
INTRO = "src/mods/n2o_intro_plugin.c"
MANIFEST = "mods/preloaded/packages/n2o.gameplay/1.5.0/manifest.toml"


def make_template(dest: Path) -> None:
    """A tree the gates accept: what tests edit or the compiler reads is copied to local disk
    once per run (the checkout may be on a network share); the rest is linked, read-only."""
    def fill(src: Path, dst: Path, copied: dict):
        dst.mkdir(parents=True, exist_ok=True)
        for path in src.iterdir():
            if path.name.startswith(".") or path.name == "__pycache__":
                continue
            rule = copied.get(path.name)
            if isinstance(rule, dict):
                fill(path, dst / path.name, rule)
            elif rule:
                copy = shutil.copytree if path.is_dir() else shutil.copy
                copy(path, dst / path.name)
            else:
                (dst / path.name).symlink_to(path)
    fill(gates.REPO, dest, {
        "src": True, "mods": True, "cmake": True, "CMakeLists.txt": True, "game.toml": True, "AGENTS.md": True, "README.md": True,
        "tools": {"perf": True, "build.sh": True},
        "psxrecomp": {"runtime": {"include": True, "runtime.cmake": True}, "recompiler": {"include": True}},
    })


class Tree(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "tree"
        shutil.copytree(os.environ["N2O_GATE_TEMPLATE"], self.root, symlinks=True)

    def edit(self, rel: str, old: str, new: str):
        path = self.root / rel
        text = path.read_text(encoding="utf-8")
        self.assertIn(old, text, f"fixture drifted: {rel}")
        path.write_text(text.replace(old, new, 1), encoding="utf-8")

    def append(self, rel: str, code: str):
        with (self.root / rel).open("a", encoding="utf-8") as f:
            f.write("\n" + code + "\n")

    def new_rules(self, compile_check=False, build_dir=None) -> set[str]:
        audit = gates.Audit(self.root, build_dir, compile_check)
        new, _, _ = gates.compare(audit.findings, gates.read_baseline(self.root / gates.BASELINE))
        return {f.rule for f in new}

    def test_clean_tree_has_nothing_new(self):
        self.assertEqual(self.new_rules(compile_check=True), set())

    def test_R1_fp_environment(self):
        self.append(REACTIVE, "#include <fenv.h>\nstatic void bad(void) { fesetround(0); }")
        self.assertIn("R1", self.new_rules())

    def test_R2_new_accessor_in_hot_loop(self):
        self.edit(TUBES, "for (uint32_t i = 0; i < N2O_ENEMY_BYTES; i++)\n",
                  "for (uint32_t i = 0; i < N2O_ENEMY_BYTES; i++, (void)psx_mod_read_word(0))\n")
        self.assertIn("R2", self.new_rules())

    def test_R2_follows_helpers_called_from_a_hot_loop(self):
        self.edit(REACTIVE, "static void n2o_count_page(uint16_t page)\n{",
                  "static void n2o_count_page(uint16_t page)\n{\n    (void)psx_mod_read_byte(page);")
        self.assertIn("R2", self.new_rules())

    def test_R3_io_in_hot_code(self):
        self.edit(REACTIVE, "s_env[tap].slow = slow;", 's_env[tap].slow = slow;\n    printf("x");')
        self.assertIn("R3", self.new_rules())

    def test_hotpath_mark_extends_the_corpus(self):
        self.append(GAMEPLAY, "/* @hotpath */\nstatic void bad(void) { for (int i = 0; i < 3; i++) "
                              "psx_mod_write_byte(0, 0); }")
        self.assertIn("R2", self.new_rules())

    def test_T2_unbounded_guest_loop(self):
        self.append(GAMEPLAY, "static void bad(uint32_t a) { while (psx_mod_read_word(a) != 0) a += 4; }")
        self.assertIn("T2", self.new_rules())

    def test_W1_unguarded_macro_generated_vblank_writer(self):
        self.edit("src/mods/n2o_cheats_plugin.c", "if (n2o_resident() && psx_mod_read_byte",
                  "if (psx_mod_read_byte")
        self.assertIn("W1", self.new_rules())

    def test_W1_override_without_guard(self):
        self.edit(INTRO, "k_play_movie_guard, 4, 0", "NULL, 0, 0")
        self.assertIn("W1", self.new_rules())

    def test_W2_W4_blind_code_patch(self):
        self.append(GAMEPLAY, "static void bad(void) { psx_mod_write_code_word(0x80030000u, 0u); }")
        self.assertLessEqual({"W2", "W4"}, self.new_rules())

    def test_W3_instruction_through_data_accessor(self):
        self.append(GAMEPLAY, "static void bad(void) { psx_mod_write_word(N2O_LIVES_INSN_ADDR, 0u); }")
        self.assertIn("W3", self.new_rules())

    def test_N1_netplay_guard_removed(self):
        self.edit(REACTIVE, "(void)address;\n    if (psx_netplay_active())\n        return;\n    n2o_publish",
                  "(void)address;\n    n2o_publish")
        self.assertIn("N1", self.new_rules())

    def test_N2_host_clock(self):
        self.append(GAMEPLAY, "#include <time.h>\nstatic long bad(void) { return (long)time(NULL); }")
        self.assertIn("N2", self.new_rules())

    def test_M1_feature_on_by_default(self):
        self.edit(MANIFEST, "default_enabled = false", "default_enabled = true")
        self.assertIn("M1", self.new_rules())

    def test_M2_unregistered_plugin_id(self):
        self.edit(MANIFEST, 'id = "n2o.gameplay.invincible"', 'id = "n2o.gameplay.nothing"')
        self.assertIn("M2", self.new_rules())

    def test_M3_unlisted_hook_address(self):
        self.edit("game.toml", '"0x80045214", ', "")
        self.assertIn("M3", self.new_rules())

    def test_B1_banned_flag_in_text_and_in_build(self):
        self.append("CMakeLists.txt", "add_compile_options(-ffast-math)")
        self.assertIn("B1", self.new_rules())
        build = self.root / "b"
        build.mkdir()
        (build / "build.ninja").write_text("".join(
            f"build CMakeFiles/x.dir/src/mods/{p.name}.o: CC {p}\n  FLAGS = -O3\n"
            for p in (self.root / "src/mods").glob("*.c")))
        findings = gates.Audit(self.root, build, False).findings
        self.assertEqual(sum(f.detail.startswith("effective") for f in findings), 9)

    def test_B2_warning(self):
        self.append(GAMEPLAY, "static int bad(int unused) { return 0; }")
        self.assertIn("B2", self.new_rules(compile_check=True))

    def test_F1_port_is_float_only(self):
        for tree in gates.PORT_TREES:           # drop the links into the real port, then use an empty folder
            (self.root / tree).unlink(missing_ok=True)
        path = self.root / "n2o_core/a.c"
        path.parent.mkdir()
        path.write_text('/* double 1.0 */ static float f(float x) { return sqrtf(x) * 1.5f + 0x1e5 + (float)"1.0"[0]; }')
        self.assertEqual(self.new_rules(), set())
        for bad in ("double d;", "float a = 1.5;", "float a = 1e3;", "float a(float x) { return sin(x); }"):
            path.write_text(bad)
            self.assertIn("F1", self.new_rules(), bad)

    def test_G1_shader_outputs(self):
        for tree in gates.PORT_TREES:
            (self.root / tree).unlink(missing_ok=True)
        path = self.root / "n2o_3ds/a.v.pica"
        path.parent.mkdir()
        head = ".out pos position\n.out uv texcoord0\n.proc main\n"
        path.write_text(head + "\tdp4 pos.x, a, b\n\tdp4 pos.y, a, b\n\tmov pos.zw, b\n\tmov uv, b ; mov uv.x, c\n")
        self.assertEqual(self.new_rules(), set())
        for bad in ("\tmov pos, a\n\tmov uv.xy, b\n", "\tmov pos, a\n\tmov uv, b\n\tmov uv.x, c\n", "\tmov pos, a\n"):
            path.write_text(head + bad)
            self.assertIn("G1", self.new_rules(), bad)

    def test_H0_corpus_names_a_ghost(self):
        path = self.root / gates.CORPUS
        data = json.loads(path.read_text(encoding="utf-8"))
        data["seed"][0]["symbols"].append("n2o_gone")
        path.write_text(json.dumps(data), encoding="utf-8")
        self.assertIn("H0", self.new_rules())

    def test_E0_and_exemption_grammar(self):
        line = "static void bad(void) { psx_mod_write_code_word(0x80030000u, 0u); }"
        pin = "/* @perf-exempt W2,W4 — planted. measured n/a. Verified %s. */\n"
        self.append(GAMEPLAY, pin % gates.date.today().isoformat() + line)
        self.assertEqual(self.new_rules(), set())
        self.append(GAMEPLAY, pin % "2000-01-01" + "/* @perf-exempt because */")
        self.assertIn("E0", self.new_rules())

    def test_fixed_debt_goes_stale(self):
        self.edit(TUBES, "psx_mod_write_byte(N2O_ENEMY_TABLES + i, s_enemies[i]);", ";")
        audit = gates.Audit(self.root, None, False)
        _, _, stale = gates.compare(audit.findings, gates.read_baseline(self.root / gates.BASELINE))
        self.assertTrue(stale)

    def test_doc_audit_is_clean_then_catches_drift(self):
        self.assertEqual(audit_docs.audit(self.root), [])
        self.append("AGENTS.md", "See `tools/perf/nope.py` and `n2o_no_such" + "_function`.\n\n### Z9 — invented")
        self.append("README.md", "Run `tools/gone.sh`, see [guide](docs/gone.md).")
        self.assertEqual(len(audit_docs.audit(self.root)), 5)


class VerifyIdentical(unittest.TestCase):
    def test_comment_is_identical_and_constant_differs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for d in ("src/mods", "tools", "psxrecomp/runtime/include", "psxrecomp/recompiler/include"):
                (root / d).mkdir(parents=True)
                (root / d / "keep.h").write_text("")
            shutil.copy(gates.REPO / "tools/verify_identical.sh", root / "tools")
            source = root / "src/mods/a.c"
            source.write_text("int f(int x) { return x + 1; }\n")
            git = ["git", "-C", tmp, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false"]
            for args in (["init", "-q"], ["add", "-A"], ["commit", "-qm", "base"]):
                subprocess.run(git + args, check=True)

            def run():
                return subprocess.run(["bash", str(root / "tools/verify_identical.sh")],
                                      capture_output=True, text=True)

            source.write_text("/* moved */\nint f(int x) { return x + 1; }\n")
            self.assertEqual(run().returncode, 0, run().stdout)
            source.write_text("int f(int x) { return x + 2; }\n")
            self.assertEqual(run().returncode, 1, run().stdout)


def run_one(test_id: str) -> tuple[str, bool, str]:
    result = unittest.TestResult()
    unittest.defaultTestLoader.loadTestsFromName(test_id, sys.modules[__name__]).run(result)
    return test_id, result.wasSuccessful(), "".join(t for _, t in result.errors + result.failures)


if __name__ == "__main__":
    ids = [f"{c.__name__}.{n}" for c in (Tree, VerifyIdentical)
           for n in unittest.defaultTestLoader.getTestCaseNames(c)]
    with tempfile.TemporaryDirectory() as tmp:
        os.environ["N2O_GATE_TEMPLATE"] = f"{tmp}/template"
        make_template(Path(tmp) / "template")
        with ProcessPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
            results = list(pool.map(run_one, ids))
    for name, ok, text in results:
        if not ok:
            print(f"FAILED {name}\n{text}")
    failed = sum(not ok for _, ok, _ in results)
    print(f"{'FAIL' if failed else 'PASS'}: {len(results)} self-tests, {failed} failed")
    sys.exit(1 if failed else 0)
