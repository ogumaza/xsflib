# xsflib

xsflib is a C++20 library for players and rippers of the PSF family of formats, often called xSF. It contains the parts
that don't depend on a console: the PSF container and its tags, playback with length, fade and seeking, the frames of
command-line play and rip tools, a foobar2000 input component and an XMPlay input plugin.

Each module is a static library. A project links the ones it uses.

| Module | What it contains |
|---|---|
| `xsflib::common` | Byte order, bounds-checked reads of binary files, bytes mapped at an address, bits read from the top of each byte or word, ASCII and UTF-8 helpers, numbers as text, files and their UTF-8 paths, WAV files, SHA-1, SHA-256, memory images, the time since a point of the steady clock, and exceptions that hold the kind of a failure beside the message (`kind_error.h`) |
| `xsflib::console` | A command-line tool's console: the arguments in UTF-8 on Windows, UTF-8 or line-buffered output, and a window that waits before it closes |
| `xsflib::psf_container` | The PSF container without zlib: the header, the tags and the times in them. A reader passes its decompressor |
| `xsflib::psf` | The PSF container with zlib's decompressor and writer. Also the programs and sets of the formats that copy a set's files into their programs, and of the formats that keep each file once. The walk over a set's files that those loaders use serves other formats too |
| `xsflib::player` | A template of playback with length, fade and seeking on a format's player. Also the parts that every format's player shares, and rendering ahead on a worker thread |
| `xsflib::cli` | WAV and FLAC output, the frames of a format's play tool and rip tool, and a tool's jobs spread over threads. It links `xsflib::console` |
| `xsflib::rip` | The names of a rip's files, functions for rip tools, and the length analysis that times a sequence on a model of a game's sound code |
| `xsflib::rom_set` | The ROM sets of arcade boards: a reader of ZIP archives, and a loader that finds a game's chips by SHA-1 and size in an archive or a folder and puts the image together. Requires zlib, and is built when `xsflib::zlib` exists |

Playback fades a track out over its fade time with a gain of (1 - t/D)^p, where t is the time into the fade, D is the
fade time and p is the fade curve's exponent. The default exponent is 2, the square: fades on official soundtrack albums
follow about that curve. The level falls faster at first than in a linear fade, and the last part of the fade is close
to silence. An exponent of 1 gives a linear fade. Versions before 1.12.0 faded that way, and so do the other PSF players
that have been checked. The exponent ranges from 0.5 to 4. A play tool takes it as `--fade-exponent P`, and the
foobar2000 component and the XMPlay plugin as "Fade curve exponent" next to the default length and fade. It changes only
how a track plays, never a file. The square and the linear fade render the same samples on every platform, while other
exponents use `std::pow` and may differ by a step.

A rip's length tags come from the timing of its sequence (`rip/length_tags.h`). A loop gets `length` at the end of its
second pass and `fade=7`, with `loop_start` and `loop_length` for one pass of its loop. A piece that ends gets `length`
at its last sound and `fade=1`. A piece that holds a note without end fades like a loop but gets no loop tags, and
neither does a loop whose tracks loop at different lengths. A loop whose tracks repeat at one length, up to 50 ms apart,
keeps its loop tags when the model of the sound code reports the passes of those tracks. `length` and the loop tags are
written as "m:ss.mmm" and `fade` as whole seconds. The times count from the first sample that isn't 0, where players
start once they skip the silence before a track. A rip tool whose emulation makes sound before its analysis starts
counts from the start of the track instead. A player still counts from the first sample of its emulation that isn't 0,
so it plays the times of such a rip later by the time from the start of the track to that sample.

`length` is `loop_start` plus two times `loop_length`, or less when the loop starts before the first sound: `loop_start`
is then 0:00.000, and the pass keeps its length. The same holds for a loop with no intro whose first pass is up to 50 ms
shorter than the next. A player that plays another number of passes counts the passes in `length` as (`length` -
`loop_start`) / `loop_length`, rounded up, and ends N passes at `length` + (N - that count) × `loop_length`.
The plugins treat `loop_start` and `loop_length` like `length` and `fade`: they don't show them as metadata, and they
keep them when they write tags.

A player can play each track the way a soundtrack album does (`include/xsflib/player/settings.h`). By default it skips
the silence before the first sound, plays 0.5 s of silence, then the track as its tags say, and 1 s of silence after it.
After a loop, the silence follows the fade. After a piece that ends, its fade counts toward the silence, and a silence
at the end of the piece gives way to the silence after it: the track ends 1 s after its last sample over -72 dB, if
that's sooner. Eight settings change this: "Skip silence at the start", "Silence before a track", "Loops" (the number of
passes, from the tags `loop_start` and `loop_length`), "One pass for long loops", "Fade length" for loops, "Silence
after a track", "Ignore length and fade tags" and "Skip silence at the end". The play tool takes them as
`--keep-opening`, `--start-silence T`, `--loops N`, `--one-pass-over T`, `--loop-fade T`, `--end-silence T`,
`--ignore-tags` and `--keep-ending`. `--raw` plays a file as it is, with no skip and no added silence. `PlaybackOptions`
on its own adds no silence and skips nothing. A format's player sets `kLengthOrigin` to say whether its length tags
count from the boot or from the first sound. The first sound is the first sample that isn't 0, or the first louder than
the player's `kSoundLevel`. The silences, the loops and the fades never change a file.

`include/xsflib/known_bugs.h` describes the known bugs of a game's sound driver: faults that a model plays because the
console plays them. Each library that models a driver declares the driver's bugs in a `known_bugs.h` beside it, and code
that plays one asks a `KnownBugs` value whether to play the bug or its fix. By default every bug plays, as on the
console. An enhanced mode fixes them, and the setting `KnownBugSetting` can play them or fix them in any mode. The
header's comment gives the test that a fault passes to count as a known bug. `include/xsflib/player/power_on.h` keeps
the power-on state of a program run, for a game whose first music after power-on sounds different from its later music.
A set marks the word that a player clears for a later start with the tag `_power_on`, which the plugins hide like
`length`.

`include/xsflib/foobar2000/input.h` is a foobar2000 input component as a template on a format's traits.
`include/xsflib/xmplay/input.h` is an XMPlay input plugin as a template on a format's traits. `xsflib::testing` contains
checks for unit tests, a channel log, the SHA-256 of a render's samples (`testing/samples_sha256.h`), helpers for the
tests of a format's sets (`testing/sets.h`) and a new temporary folder for each run of a test (`testing/temp_folder.h`).
The channel log records a sound's output and its channels. Two logs of one sound can be compared line by line.
`xsflib::testing` also checks the seeks in a whole track (`testing/seeks.h`), builds ZIP archives in memory
(`testing/zip_archive.h`) and makes the arguments of a program's main from strings (`testing/command_line.h`).
It captures what a call prints to stdout and stderr, for a check of messages word for word (`testing/capture.h`).
It reads FLAC recordings with libFLAC (`testing/flac.h`, which requires `xsflib::flac`). It also counts the cases in
which a model of the game code and the game code differ (`testing/oracle_tally.h`). It reads a test's file whole
(`testing/files.h`), checks a timing of the length analysis (`testing/timing.h`) and compares two floating-point values
within an absolute tolerance (`testing/near.h`). It gives the kind of the `KindError` that a call throws
(`testing/kind_of.h`). A test program that writes the files it builds for another program reads `--write <folder>` and
writes them with `testing/write_mode.h`. A check of a model against a game's code compares a record in the game's
memory with the model's copy through `testing/records.h`.

`docs/command-line.md` is the standard of the command-line tools built on xsflib: the exit codes, which stream each
message goes to, `--quiet`, the fixed messages, the layout of the help, the tag that names the ripper and the About
text. The frames of the play tool and the rip tool follow it. `cli/help.h` builds a help in its layout, and
`cli/streams.h` gives the stream of the output that was asked for and the stream of the progress lines.

`cmake/XsflibApps.cmake` builds common parts of a program: the Windows version resource, the UTF-8 code page and the
large address space of a 32-bit program, the macOS droplet apps, the foobar2000 component and the XMPlay plugin. A
project includes `cmake/XsflibDeploymentTarget.cmake` from its submodule before its first `project()`. Its Mac builds
then run on macOS 11.0 and later. A value of `CMAKE_OSX_DEPLOYMENT_TARGET` on the command line, or of
`MACOSX_DEPLOYMENT_TARGET` in the environment at the first configure of a build folder, takes the place of 11.0. The
project includes `cmake/XsflibProject.cmake` from its submodule before it adds the libraries. `xsflib_project` sets the
C++ standard, a release build by default, the static C runtime and the compiler options that keep the output the same
on both platforms. It stops a Mac build that has no deployment target. Its Release and MinSizeRel builds drop the
functions that nothing uses, and on macOS and Linux the unused data too. With Apple's Clang and with clang-cl, they're
also optimised at link time (ThinLTO). clang-cl gets ThinLTO only with LLVM's linker and archiver, lld-link and
llvm-lib. Visual Studio's ClangCL toolset uses them, and under another generator CMake has to find them. The clang-cl
Release builds of `xsflib_project` are reproducible: two Release builds of the same sources give the same programs and
DLLs. Its Debug builds on macOS check the preconditions of the C++ standard library, such as an index in range, as Debug
builds on Windows do. With clang-cl and a single-configuration generator (Ninja, NMake), a release build requires
`-DCMAKE_BUILD_TYPE=Release`. CMake sets `CMAKE_BUILD_TYPE` to Debug there before xsflib can set Release.
`xsflib_add_libraries` adds the libraries from the project's submodules. `xsflib_project` adds them too when given
`LIBRARIES`. `ENABLE` lists variables, such as the libraries' options, that it sets to ON before it adds them.
`xsflib_sign_bundle` signs a macOS bundle ad hoc after each build. `cmake/XsflibPresets.json` has `release` and `debug`
presets for configuring, building and testing. A project's `CMakePresets.json` includes it from the submodule. The
include requires presets version 4. That version requires CMake 3.23 or later.

`ci/` contains composite actions for a project's GitHub workflows: building and testing, the steps of a release, the
foobar2000 SDK and component, and the XMPlay plugin SDK and plugin. A workflow checks the project out with its
submodules, then uses an action by its path in the checkout, such as `uses: ./externals/xsflib/ci/build-and-test`.

## Building

xsflib requires CMake 3.20 or later and a C++20 compiler. The tests' checks come from seqlib, a Git submodule at
`externals/seqlib`. Clone with `git clone --recurse-submodules`, or run `git submodule update --init` in an existing
clone. Without the submodule, the build requires an installed seqlib.

xsflib supports macOS on Apple Silicon and Windows x64 built with clang-cl. Other platforms and compilers aren't
supported. An XMPlay plugin and a foobar2000 component for 32-bit foobar2000 are the exceptions. XMPlay is a 32-bit
program, and its plugins build for 32-bit Windows with clang-cl (`-A Win32 -T ClangCL`). The 32-bit component builds
the same way.

- **Windows x64**: Visual Studio 2022 with the C++ workload and its "C++ Clang tools for Windows" component. Configure
  with `cmake -S . -B build -A x64 -T ClangCL` in place of the first command below.
- **macOS on Apple Silicon**: Xcode's command-line tools (`xcode-select --install`) and CMake (from cmake.org or
  Homebrew).

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

`xsflib::psf` and `xsflib::rom_set` require zlib, and FLAC output requires libFLAC. An installed copy of each library
is used if CMake finds one. Otherwise CMake downloads and builds it. On macOS, CMake downloads Zstandard, liblzma and
libFLAC and links them into the programs, unless the project that adds xsflib provides them. Copies installed with a
package manager, such as Homebrew's, are built for the macOS release that the package manager targets. A program linked
with them starts only where the same copies are installed.

Output is meant to be the same on both platforms. xsflib turns off the contraction of floating-point operations into
fused multiply-adds. A project that includes xsflib's headers should build its sources the same way.

Compressed data is the exception. zlib and libFLAC compress differently from one build to another. A system's copy may
differ from the one that CMake downloads. The decompressed programs and the audio are the same.

## Options

| Option | Default | Effect |
|---|---|---|
| `XSFLIB_PSF` | on when built alone | `xsflib::psf` and the player framework. Requires zlib. |
| `XSFLIB_CLI` | on when built alone | `xsflib::cli`, WAV and FLAC output. Requires libFLAC. |
| `XSFLIB_ZSTD` | off | Zstandard alone, as `xsflib::zstd`. |
| `XSFLIB_ZLIB` | off | zlib alone, as `xsflib::zlib`, for `xsflib::rom_set`. |
| `XSFLIB_DISC_LIBRARIES` | off | zlib, Zstandard, liblzma and bzip2, as `xsflib::zlib`, `xsflib::zstd`, `xsflib::lzma` and `xsflib::bzip2`, for a library that reads disc images. |
| `XSFLIB_TESTS` | on when built alone | The tests, registered with CTest. |
| `XSFLIB_INSTALL` | off | Installs the headers, the libraries and the CMake package. The libraries that CMake downloaded, and the seqlib in the submodule, install with xsflib in the same prefix. |

## Using xsflib

Each module is a static library with an alias, such as `xsflib::psf`. A project links the modules it uses. xsflib also
provides the libraries it uses as `xsflib::zlib`, `xsflib::zstd`, `xsflib::lzma`, `xsflib::bzip2` and `xsflib::flac`,
and the checks for unit tests as `xsflib::testing`. `xsflib::testing` uses seqlib's checks. A project that uses seqlib
adds it before xsflib. xsflib then uses that copy. Otherwise xsflib adds the copy in its submodule `externals/seqlib`,
and builds only what a target links.

Below another project, the options are off by default. A project turns on the ones it uses before it adds xsflib.

As a Git submodule:

```cmake
set(XSFLIB_PSF ON)
add_subdirectory(externals/xsflib EXCLUDE_FROM_ALL)
target_link_libraries(my_player PRIVATE xsflib::psf)
```

With FetchContent:

```cmake
include(FetchContent)
FetchContent_Declare(xsflib GIT_REPOSITORY <the repository's URL> GIT_TAG <a release tag>)
set(XSFLIB_PSF ON)
FetchContent_MakeAvailable(xsflib)
target_link_libraries(my_player PRIVATE xsflib::psf)
```

From an installed copy (`cmake --install build` after configuring with `-DXSFLIB_INSTALL=ON`):

```cmake
find_package(xsflib 1.0 REQUIRED)
target_link_libraries(my_player PRIVATE xsflib::psf)
```

## Credits

- **PSF** was developed by Neill Corlett. He and Necrosaro came up with the idea.
- [foo_input_vio2sf](https://www.foobar2000.org/components/view/foo_input_vio2sf),
  [foo_input_usf](https://www.foobar2000.org/components/view/foo_input_usf) and
  [foo_input_gsf](https://www.foobar2000.org/components/view/foo_input_gsf), by kode54 (reference only, no code used)

## Licence

xsflib is under the MIT licence (`LICENSE`). `THIRD-PARTY-NOTICES.md` lists the libraries it uses and their licences.
