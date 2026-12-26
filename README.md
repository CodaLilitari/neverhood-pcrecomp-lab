# neverhood-pcrecomp-lab

A reproducible static-recompilation baseline for the September 1996 US Windows release of *The Neverhood*. [OpenNeverhood](https://github.com/CodaLilitari/OpenNeverhood) is the companion native project. This lab answers a specific question for each ported routine. Does the compiled translation produce the same observable result as the original x86 code on the same inputs?

Bring your own game. No disc, executable, original data, generated C, disassembly, media or game binary belongs in this repository. Keep all outputs, dependencies, caches and the toolkit outside the checkout.

## Reference run

| Stage | Result |
| --- | --- |
| Image | PE32, 810,496 bytes, base 0x00400000, entry 0x00494F30 |
| PCRecomp | [sp00nznet/pcrecomp at d0e6a59](https://github.com/sp00nznet/pcrecomp/tree/d0e6a59009a848c38bd60d86f5de25010b472ce4) |
| Recovered code bytes | 616,684 of 640,000 (96.36%) |
| Dispatch | 7,375 lifted bodies and 2,956 aliases, 10,331 entries total |
| Translation | 52 C chunks, 0 reported lift errors, 2 missing terminators, 4 catch points |
| Unimplemented occurrences | 2 × `insb`, 1 × `cli`, 1 × `sti` |
| Build | Generated units and dispatch compiled with x86 MSVC. Linux x86-64 Clang linked against the upstream Win32 HLE. |
| Differential checks | 6,581 resource searches and 1,000 clock round trips passed |
| Unmodified Linux import layer | 118 of 129 imports bound |

The static coverage percentage describes bytes visited. It says nothing about the percentage of playable scenes. The import probe deliberately stops before the entry point. The differential checks run three specific routines with an isolated register and memory fixture. Other code paths need separate evidence.

## Reproduce

Use Python 3.11 or later, Git, CMake 3.20+, and a C11 compiler. On Linux install SDL2 and SDL2_ttf development headers, pkg-config and Ninja. Run the following from an external workspace containing the lab checkout. The virtual environment and private files must stay outside it.

```sh
lab="$PWD/neverhood-pcrecomp-lab"
git clone https://github.com/sp00nznet/pcrecomp.git pcrecomp
git -C pcrecomp checkout --detach d0e6a59009a848c38bd60d86f5de25010b472ce4
python3 -m venv env
. env/bin/activate
export PYTHONDONTWRITEBYTECODE=1
python -m pip install -r "$lab/requirements.txt"
python "$lab/import_disc.py" "/path/to/your/disc.zip" retail
python "$lab/baseline.py" retail/NHC.EXE pcrecomp private
python "$lab/oracle.py" retail/NHC.EXE private/cases.txt --banks retail
cmake -S "$lab" -B build -G Ninja -DPCRECOMP="$PWD/pcrecomp" -DBASELINE="$PWD/private"
cmake --build build --parallel 1
build/verify_calls private/cases.txt
build/verify_host retail/NHC.EXE
```

`import_disc.py` accepts a single Mode 1/2352 BIN or a 2048-byte-sector ISO, including a ZIP containing one such image. It reads ISO 9660 directly and writes only NHC.EXE, seven BLB banks and a checksum manifest. If you already have these files, put them in the external retail folder and omit the import. The supported executable has SHA-256 `82bf1e31ad6c811a4915f49da1a5ea841cc23b37b0ee212c6d90fddbba97d011`. Select fresh output paths for new runs.

On Windows, an x86 Visual Studio developer prompt can build the `lifted` target with the same CMake inputs. The executable checks currently target Linux. Run those on the same private lift with Linux paths, including when using WSL.

## Understanding the checks

* `oracle.py` emulates only the three original routine addresses with Unicorn. It never starts a retail process. The search at `0x493A60` uses a sorted prefix and a short, unsorted tail of 12-byte records. Cases include an empty table, lengths near the binary-search threshold, hits, misses, and, with `--banks`, all 2,748 unique retail IDs. `0x451160` and `0x451180` convert rates to integer milliseconds and back. The round trip is intentionally lossy.
* `verify_calls` replays the recorded case file through the generated dispatch. A mismatch returns nonzero. Keep the case file private because it can include disc identifiers.
* `verify_host` tests the unmodified PCRecomp import boundary. Exit 2 is the expected diagnostic at this pin. The missing imports are LocalHandle, TerminateThread, IsIconic, and SMACKW32 ordinals 14, 18, 19, 21, 23, 27, 32 and 36. The US disc's DLL uses stdcall. The ordinals and stack cleanup differ from Hellbender.
* The supported target is the unmodified owner-provided retail image. The scripts make no changes to it. Only use your own trusted data with the experimental runtime.

## Credits and terms

Andrei Kiralv and Coda Lilitari (via OpenAI Codex). Thanks to [sp00nz](https://github.com/sp00nznet) for PCRecomp and the [OpenOutwars lab](https://github.com/CodaLilitari/outwars-pcrecomp-lab) team for the executable-oracle method. See [LICENSE](LICENSE), [the attribution addendum](LICENSE-ADDENDUM.md) and [NOTICE](NOTICE). Third-party dependencies and game content have their own terms.
