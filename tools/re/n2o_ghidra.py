#!/usr/bin/env python3
"""n2o_ghidra.py v1.00 -- pseudo-C for N2O.EXE and NEW.EXE with Ghidra headless.

    n2o_ghidra.py [n2o] [new]     -> analysis/pseudo/ovl_n2o/<ADDRESS>.c, analysis/pseudo/ovl_new/...

The project lives in analysis/ghidra and is rebuilt on every run. Names come from
decomp/names/functions.csv and tools/re/names.csv, struct types from tools/re/structs.txt,
which functions take a Game*, Object* or Player* first from tools/re/parameters_<section>.txt,
whole prototypes from tools/re/prototypes_<section>.txt. Set GHIDRA_HOME if Ghidra is not in
~/tools/ghidra-12.1.4. Needs `n2o_re.py extract` first.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

import n2o_re
import n2o_structs

HERE = Path(__file__).resolve().parent
WORK = n2o_re.ROOT / "analysis" / "ghidra"
HOME = Path(os.environ.get("GHIDRA_HOME", Path.home() / "tools" / "ghidra-12.1.4"))


def run(section):
    img = n2o_re.Image(section)
    project = WORK / section
    if list(project.glob("*.lock")):                   # Ghidra's own lock: another run has it open
        raise SystemExit(f"{project} is open in another Ghidra; wait for it to finish")
    shutil.rmtree(project, ignore_errors=True)
    project.mkdir(parents=True)
    body = project / f"{img.csv_name}.bin"             # the program without its 0x800-byte header
    body.write_bytes(img.raw[0x800:0x800 + img.size])
    table = project / "functions.tsv"
    table.write_text("".join(f"{f:08x}\t{end:08x}\t{(img.proposed.get(f) or name).replace(' ', '_')}\n"
                             for f, (end, name, _) in sorted(img.funcs.items())))
    types = project / "n2o_types.h"
    types.write_text(n2o_structs.header(n2o_structs.load()))
    env = dict(os.environ, GHIDRA_HEADLESS_MAXMEM="4G")
    env.pop("DISPLAY", None)
    subprocess.run(["nice", "-n", "15", str(HOME / "support" / "analyzeHeadless"), str(project), section,
                    "-import", str(body), "-loader", "BinaryLoader", "-loader-baseAddr", f"{img.load:#x}",
                    "-processor", "MIPS:LE:32:default", "-max-cpu", "4", "-scriptPath", str(HERE / "ghidra"),
                    "-noanalysis", "-postScript", "N2OExport.java", str(table), str(types),
                    str(HERE / f"prototypes_{section}.txt"),
                    str(n2o_re.ROOT / "analysis" / "pseudo" / img.csv_name), f"{n2o_re.GP[section]:x}",
                    str(HERE / f"parameters_{section}.txt")],
                   env=env, check=True)


if __name__ == "__main__":
    for s in sys.argv[1:] or ("n2o", "new"):
        if s not in n2o_re.GP:
            raise SystemExit(__doc__)
        run(s)
