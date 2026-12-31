# Upstream code in this repo

N2O Remixed carries its engine and libraries as plain folders, one repository
with no submodules. Each folder started as a copy of the upstream commit below.
Changes made here since then are ordinary commits in this repo; `git log -- <folder>` lists them.

| Folder | Upstream | Copied at commit | License |
|---|---|---|---|
| `psxrecomp/` | https://github.com/RetroPortingToolKit/psxrecomp | `fb0e18f5bc` + 2 N2O commits (`edbafa58` CD-audio PCM observer, `632c9810` macOS executable identity), i.e. `632c98103dbb767698f0021da52e0c93d5238cd8` | PolyForm Noncommercial 1.0.0 (`psxrecomp/LICENSE`) |
| `psxrecomp/lib/recomp-net/` | https://github.com/RetroPortingToolKit/recomp-net | `b5a73793ca08d6a31b2b10c7337a5e45c230ec00` | MIT (`psxrecomp/lib/recomp-net/LICENSE`) |
| `psxrecomp/lib/retcomm-rbengine/` | https://github.com/RetroPortingToolKit/rbengine | `28a2a472986a7d692d0378a22e756b0936413507` | MIT |
| `recomp-ui/` | https://github.com/RetroPortingToolKit/recomp-ui | `042e21dd4945f92538c12ac69f9cecac629c3c15` | MIT |
| `third_party/enet/` (native port) | https://github.com/lsalzman/enet | tag v1.3.18, `2662c0de09e36f2a2030ccc2c528a3e4c9e8138a`; only the files the port uses, never edited (`PINNED.txt`) | MIT (`third_party/enet/LICENSE`) |
| `third_party/3ds-updater/` (native port) | https://github.com/colbyshores/3ds-updater | the commit in `third_party/3ds-updater/PINNED.txt`, never edited | MIT (`third_party/3ds-updater/LICENSE`) |
| `third_party/pycgfx/` (native port) | https://github.com/skyfloogle/pycgfx | `6c2e0cd53a5f4c3265b9aa9a1f30806f8291116e`, never edited, without its demo files (`PINNED.txt`) | MIT (`third_party/pycgfx/LICENSE`) |

## Taking an upstream update

1. Clone the upstream repo somewhere else and check out the new commit.
2. Make a patch of upstream's changes since the commit in the table:
   `git diff <old> <new> > up.patch`
3. Apply it here: `git apply --directory=<folder> --reject up.patch` (rejected hunks land in `.rej` files).
   Fix any conflicts with our own changes, rebuild, test, and commit.
4. Update the commit in this table.

`psxrecomp/` is noncommercial-licensed: N2O Remixed is a free fan project and
must stay that way. Keep every LICENSE file in place.
