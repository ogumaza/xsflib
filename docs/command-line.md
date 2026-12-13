# The command line of a tool

This standard covers three kinds of command-line tool: a rip tool, which builds the sets of a PSF format from a game
or a sound archive; a play tool, which renders the files of a format to WAV or FLAC; and a converter, which converts
the sequences of a game into MIDI, SoundFont and SFZ files. xsflib contains the frames of the rip and play tools
(`cli/rip.h` and `cli/play.h`) and the parts that every frame uses: the reading of a command line and the loop over the
inputs (`cli/tool.h`), and the layout of the help (`cli/help.h`). The unit tests of the frames check each rule here.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | Every input worked. |
| 1 | An input failed, or the run failed. |
| 2 | A bad command line. |

A bad command line is an unknown option, a missing or invalid value, options that conflict, or no input. An invalid
value of a converter's option, such as `--var 99=1`, therefore gives 2, not 1.

## Streams

| What | Rip and play tools | Converters |
|---|---|---|
| Output that was asked for: `--list`, `--info`, `--version`, `--help` | stdout | stdout |
| Progress: the line of each file, "wrote", the last line, `output:` | stderr | stdout |
| `error:`, `warning:`, `note:` | stderr | stderr |
| The help after a command line without inputs | stderr | stderr |

A `--list` prints all of its lines to stdout, headers included.

## Quiet

The rip tools and the converters take `-q, --quiet`. It silences the progress stream. Errors, warnings and the output
that was asked for still print. The help text of the option is the same in every tool: `print errors and warnings
only`.

A converter's report lists the warnings of each sequence under the line of the sequence. With `--quiet`, each warning
prints to stderr as `warning: <sequence>: <text>`. A sequence that fails gets `error: <sequence>: <text>` on stderr,
with or without `--quiet`. A sequence that the input alone can't convert, such as a piece that plays no note, gets
`warning: <sequence>: not converted: <reason>` on stderr. It doesn't count as a failure for the exit code.

## Messages

A message is one line, lower case after its prefix, with no final period. Two points are joined with "; ". A third
point goes on a second line that starts with `note: `. The prefixes are `error: `, `warning: ` and `note: `. An error
about one input is `error: <input>: <text>`.

A count names its noun in the number that the count requires, verbs included: "1 song plays no notes and is left out",
"2 songs play no notes and are left out". `Counted` and `Plural` in `text.h` give the words.

These texts are fixed. No tool words them another way:

- `error: unknown option X (see --help)`
- `error: X requires a value`
- `error: --mode must be game or archive`
- `error: X requires N=V, not V` and `error: X V is out of range`, for an option that takes an assignment such as
  `--var 32=1` (`ParseAssignmentOption` in `cli/tool.h`)
- `error: -o requires a single <input word>`, with exit code 2. The input word is the one of the usage line.
- `Press Enter to close this window.`
- `wrote NAME (N bytes)`, for the library of a rip.
- The last line of a rip: `<input>: N mini<format> files<skipped>`, or `<input>: nothing to rip<skipped>` when the rip
  wrote no mini. The line `output: <folder>` follows a rip that wrote a mini.
- `<skipped>` is `; 3 sounds skipped (2 data missing, 1 no sound)`, or nothing when no sound was skipped. The reasons
  give the count of each cause. The noun is the tool's word for a sound, such as "sound", "track" or "song". Two
  reasons are shared: `no sound`, for a sound that makes no sound, at a volume of 0 among them, and `data missing`, for
  a sound whose data isn't in the archive. A tool may add reasons for other causes.
- A converter's last line: `done: N converted, M failed, T s`, or `done: N converted, K not converted, M failed, T s`
  when some sequences weren't converted.

## The help

Every tool prints its help in one layout, from one function (`HelpText`). The function wraps the text at 80 columns:

```
usage: <tool> [options] <input> [<input> ...]

<the paragraphs of the tool>

<the paragraph of the frame: where the files go, and drag and drop>

options:
  -o, --output DIR  <text>
  ...
  --version         show the version
  -h, --help        show this help
```

A blank line separates two paragraphs. The text of the options starts two spaces after the widest form. A form of more
than 24 characters puts its text on the next line. An option text of one sentence has no final period. A text of
several sentences is prose, with periods.

The paragraph of a rip tool's frame: `The rips go in a folder next to the input, named after it with "_<format>" added.
You can also drop files on <tool>.exe on Windows or <tool>.app on macOS.` A tool without an app for macOS prints the
sentence for Windows alone.

The paragraph of a converter's frame: `Each sequence gets <name>.mid, <name>.sf2 and an SFZ file for each track in
sfz/<name>. Shared samples go in sfz/samples. The files go in a folder next to the input, named after it with
"_<program>" added. You can also drop files on <program>.exe on Windows or <App>.app on macOS.`

A rip tool's options come in this order. The tool gives the parts in angle brackets:

| Form | Text |
|---|---|
| `-o, --output DIR` | put the rips in DIR |
| `--list` | list `<what>`, then stop |
| `--mode game\|archive` | the text of the tool, for a format with both modes |
| `--archive PATH` | rip only this sound archive of a game (`<where its path is>`) |
| `--only REGEX` | rip only the `<sounds>` whose label matches, or the text of the tool |
| `--bgm` | rip only the music, then the detail of the tool |
| `--no-length` | skip the length analysis and omit the length and fade tags, or the text of a tool whose rips still run the analysis, then the detail of the tool |
| the options of the tool | one block |
| `--jobs N` | the number of `<length analyses>` that run at once (default: the number of CPU threads`[, and at most N in a 32-bit build]`) |
| `-q, --quiet` | print errors and warnings only |
| `--game NAME, --artist NAME, --year DATE, --copyright TEXT, --by NAME` | tags (--game defaults to `<what>`, --by to `<tool>`), or tags (--game defaults to `<what>`; --by is written only when given) |
| `--version` | show the version |
| `-h, --help` | show this help |

A play tool's `-o, --output FILE` reads `write FILE instead (one input only); the extension selects WAV or FLAC`, and
its `--info` reads `print the tags and the files that each input loads, without rendering`.

A converter's options come in this order: `-o, --output DIR` (put the files in DIR (one input only)), `--only REGEX`
(convert only the sequences whose name matches (for example --only `<example>`)), `--loops N`, `--fix-driver-bugs`,
`--seed N`, `--var N=V`, `--voices`, the options of the program, `--list` (list the sequences, then stop) and
`-q, --quiet`.

## The ripper tag

Every mini of a rip gets a tag named after the rip tool, with the tool's name and version as its value:
`xyzrip=xyzrip 1.2.0`. It isn't a system tag: a plugin shows it, as it shows `xyzby`. A check that hashes a rip removes
the line of the tag first. The bytes are then those of a rip without the tag, and a new version of the tool changes no
recorded hash.

## The About text of a plugin

The last line of a plugin's About text names the licence and the third-party code that the notices file names, such
as "MIT licence. Uses xsflib (MIT) and zlib."
