# Releasing the 3DS version

The installed title looks for a newer version once a start: first at the archive.org item `n2o-3ds`, and only if that does not
answer with a `n2o.cia`, at the latest release of `colbyshores/n2o-remastered` on GitHub. The code is `n2o_3ds/src/update_3ds.cpp`
over `third_party/3ds-updater`, the library of the sibling ports t2k, mdk-3ds, forsaken-3ds and turok.

**The `.cia` holds the game's art, sound and music. Whether it may be public is the owner's decision, for each release anew.
Nobody uploads one without being told to.** The item was made on 2026-12-24 with a readme only.

1. Raise `n2o_3ds/VERSION`, for example to `1.01`, and commit. The counter goes up to 15; after `1.15` comes `2.00`
   (`n2o_3ds/tools/version.py` says why). The console refuses to install a version that is not newer.
2. `tools/build_port.sh test` and `tools/build_port.sh cia`. The build reads the version back out of the file, and `cia`
   ends with `sdcheck`: a CIA that writes to the SD card in play, or was built without the emulator, is not released.
3. **Install it on a console and start it once, before it is public.** That needs FBI and goes over whatever is installed.
4. Upload the file, always under the same name, and only then set the version:

   ```bash
   sha256sum build-3ds/n2o.cia
   ia upload n2o-3ds build-3ds/n2o.cia --remote-name=n2o.cia --retries 3 --checksum
   ia metadata n2o-3ds --modify version:1.01
   ```
5. Wait until the item's tasks are done (5 to 70 minutes at the siblings), download the file again and compare the checksum.
6. Optional, for when archive.org is down: a GitHub release with the tag `v1.01` and the same file. A draft does not count.

What is not proven here: no console has installed an update of N2O yet. The library has done it for the siblings. In the
emulator the installed title asked the real servers, stayed silent without a newer version, and showed the notice when
pointed at another project's newer release; nothing was installed there.

On the card: `sdmc:/3ds/n2o/updater.cfg` (`checked=0` switches it off) and `updater.log`, which has the reason of a failure.
