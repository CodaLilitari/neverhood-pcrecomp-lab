# neverhood-pcrecomp-lab

A reproducible static-recompilation baseline for the September 1996 US Windows release of *The Neverhood*. This lab answers a specific question for each ported routine. Does the compiled translation produce the same observable result as the original x86 code on the same inputs?

The standalone lab player uses the translated retail routines and the original 640 × 480 presentation. It takes a game directory and a user directory.

**Play with [OpenNeverhood](https://github.com/CodaLilitari/OpenNeverhood).** The Windows and Linux port adds timing fixes and portable saves. Its Windows launcher can build [optional HD packs](https://github.com/CodaLilitari/OpenNeverhood#optional-hd-packs) for artwork, movies and sound from your own game files.

## Screenshots

| First room · approaching the lever | Second room · after the doorway |
| :---: | :---: |
| [![Klaymen approaches the lever in the pink first room](docs/screenshots/lever.png)](docs/screenshots/lever.png) | [![Klaymen enters the blue room with five hanging rings](docs/screenshots/rings.png)](docs/screenshots/rings.png) |

Both images are lossless captures from the standalone Linux x86-64 `nh_lab` player. [The first replay](tests/wake.txt) stopped at presentation 575. [The doorway replay](tests/door.txt) stopped at presentation 1,500. Select either image for the original 640 × 480 pixels.

**Bring your own game.** The two documentation screenshots are the only game imagery included. Keep retail files, generated code, binaries, captures, dependencies and caches outside the checkout. The screenshots illustrate compatibility. Rights in the depicted game remain with their owners.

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

On Windows, an x86 Visual Studio developer prompt can build the `lifted` target with the same CMake inputs. Use the same private lift with Linux paths when building under WSL.

## Understanding the checks

* `oracle.py` emulates only the three original routine addresses with Unicorn. It never starts a retail process. The search at `0x493A60` uses a sorted prefix and a short, unsorted tail of 12-byte records. Cases include an empty table, lengths near the binary-search threshold, hits, misses, and, with `--banks`, all 2,748 unique retail IDs. `0x451160` and `0x451180` convert rates to integer milliseconds and back. The round trip is intentionally lossy.
* `verify_calls` replays the recorded case file through the generated dispatch. A mismatch returns nonzero. Keep the case file private because it can include disc identifiers.
* `verify_host` tests the unmodified PCRecomp import boundary. Exit 2 is the expected diagnostic at this pin. The missing imports are LocalHandle, TerminateThread, IsIconic, and SMACKW32 ordinals 14, 18, 19, 21, 23, 27, 32 and 36. The US disc's DLL uses stdcall. The ordinals and stack cleanup differ from Hellbender.
* The supported target is the unmodified owner-provided retail image. The scripts make no changes to it. Only use your own trusted data with the experimental runtime.

## Running the translated game

The optional `nh_lab` target runs the generated bodies on the upstream Win32 compatibility layer. The original game owns the scene, message and animation state. The lab supplies read-only streaming WinMM handles, focus activation, the missing window and handle calls and the game's Smacker calling convention. It maps every import on the supported US image. For safety, a guest request to forcibly terminate a host thread returns access denied. Binding a name alone is no guarantee that every caller will work.

Fetch [Vespera's Smacker decoder](https://github.com/CodaLilitari/pcrecomp/blob/461e7a84901e1c16ccbab0172334dad1c8f4198e/runtime/win32hle/smack.c) from the OpenHellbender branch separately, including its [MIT license](https://github.com/CodaLilitari/pcrecomp/blob/461e7a84901e1c16ccbab0172334dad1c8f4198e/LICENSE). CMake checks the source digest. No retail DLL is loaded. Continue from the external workspace above.

```sh
pin=461e7a84901e1c16ccbab0172334dad1c8f4198e
url="https://raw.githubusercontent.com/CodaLilitari/pcrecomp/$pin"
mkdir -p decoder user
curl -fLsS "$url/LICENSE" -o decoder/LICENSE
curl -fLsS "$url/runtime/win32hle/smack.c" -o decoder/smack.c
cmake -S "$lab" -B build -DSMACK_SOURCE="$PWD/decoder"
cmake --build build --target nh_lab --parallel 1
build/nh_lab "$PWD/retail" "$PWD/user"
```

Use an existing, separate, writable directory for user data. Give the host a trusted copy of the exact executable used in the lift. To exercise the first room without displaying a window, use this test with a **new** PPM filename.

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy NH_HEADLESS=1 \
  NH_INPUT="$lab/tests/wake.txt" NH_FRAMES=575 NH_CAPTURE="$PWD/wake.ppm" \
  timeout 120 build/nh_lab "$PWD/retail" "$PWD/user"
```

The input file schedules Space key presses to advance the opening, then two mouse clicks in 640 × 480 game coordinates. Each row has a presentation number, an action and two parameters. Use `down` and `up` for a Windows virtual key and scan code, or `move`, `press` and `release` for a mouse position. Presentation count is independent of the game's timer. Inspect the result because exact poses vary with host timing. Headless capture stops the process at the selected frame and is unsuitable for testing normal shutdown or save persistence.

For a longer test, use `tests/door.txt` and `NH_FRAMES=1500`. This repeats the first interaction and tries the doorway. Set `NH_AUDIO_STATS=1` to count mixed stereo frames and frames containing a nonzero sample. Nothing is recorded. The standalone lab uses the original framebuffer for captures. A parent project can use the host callbacks in its own executable. The lab executable is built only from a standalone configuration to keep its baseline independent.

For a Windows x64 build from Linux, use a fresh build directory, `-DCMAKE_TOOLCHAIN_FILE="$lab/cmake/mingw64.cmake"` and `-DSDL_PREFIX="$PWD/mingw64"`. The compiler names assume the POSIX-thread MinGW-w64 toolchain. Merge the x86_64 prefixes of the SDL2 and SDL2_ttf MinGW development archives into that external prefix. Keep the matching runtime DLLs beside the executable. See [OpenNeverhood's build instructions](https://github.com/CodaLilitari/OpenNeverhood/blob/main/docs/build.md) for versions and the complete native build.

## Credits and terms

Andrei Kiralv and Coda Lilitari (via OpenAI Codex). Thanks to [sp00nz](https://github.com/sp00nznet) for PCRecomp and the [OpenOutwars lab](https://github.com/CodaLilitari/outwars-pcrecomp-lab) team for the executable-oracle method. See [LICENSE](LICENSE), [the attribution addendum](LICENSE-ADDENDUM.md) and [NOTICE](NOTICE). Third-party dependencies and game content have their own terms.
