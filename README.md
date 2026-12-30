# FixSomeBits UVPConvert

Converts answering machine announcement files in the `uvp` format – as used by the FRITZ!Box – to WAV and MP3 and back, with optional sound processing (volume, normalizing, filters, equalizer, compressor, noise gate, trimming, fades).

- `uvp` → WAV / MP3: listen to, archive, share or edit your announcements on the PC (current G.722 files and older Speex files)
- WAV / MP3 → `uvp`: put an announcement made on the PC back on the router
- WAV ↔ MP3 and the sound options work for any of these formats
- One 64-bit Windows program for both uses, no installation, no dependencies:
  - double-click: graphical user interface (German / English, automatically by the Windows language or chosen in the program)
  - with arguments in cmd or PowerShell: command line tool for scripts and batch jobs

## Graphical user interface

![UVPConvert user interface (English)](docs/screenshots/gui_en.png)

<details>
<summary>German user interface</summary>

![UVPConvert user interface (German)](docs/screenshots/gui_de.png)

</details>

Start `UVPConvert.exe` by double-click and drop files or folders onto the window (or use *Add files…* / *Add folder…*). Files dropped onto the program icon are opened in the GUI as well.

- The file list shows the conversion (e.g. `uvp (Speex) → MP3`), length and level of every file.
- *Target format* on the right decides what the files become: *Automatic (by source)* turns `uvp` files into MP3 and all other files into `uvp`; or choose `uvp`, WAV or MP3 for all files.
- The preview shows the original and the result as waveforms. *Play original* and *Play result* let you compare before converting; for `uvp` and MP3 targets the result is the encoded file decoded again – exactly what will be played later.
- Presets *Voice* (louder, more even) and *Clean* (less hiss and noise) set the sound options in one step; every option can also be changed by hand.
- Output folder, sample rate (WAV/MP3), MP3 bit rate and the file name for `uvp` files (e.g. directly as `uvp.0.000`) are set on the right. Settings that do not apply to the chosen target format are greyed out.
- *Language* (top right) switches the user interface between German and English. *Automatic* (default) follows the Windows display language: German for German Windows, English otherwise.
- Settings, including the language, are kept for the next start (registry key `HKEY_CURRENT_USER\Software\fixsomebits\UVPConvert`).

## Command line

```
UVPConvert [options] <file> [<file> ...]
```

`UVPConvert.exe` works as a command line tool when it is called with at least one option, when its output is redirected, or when it is started from a console window (cmd, PowerShell, Windows Terminal). cmd and PowerShell wait for it and receive its exit code (0 = OK, 1 = a file failed, 2 = wrong arguments). Without arguments, or with `--gui [<file> ...]`, the graphical user interface opens. In scripts that start the program without a console, add `--cli` to be sure the command line mode is used.

Input formats are detected from the file content: `uvp` (G.722 or older Speex), WAV and MP3. The target format is chosen with `--to`; without it, the extension of `--output` decides (`.wav`, `.mp3`, `.uvp` or a name like `uvp.0.000`), otherwise `uvp` files become MP3 and all other files become `uvp`. MP3 is the default for `uvp` files because it is small and plays everywhere; choose WAV (`--to wav`) for lossless editing or archiving.

```
UVPConvert uvp.0.000                                   -> uvp.0.000.mp3
UVPConvert --to wav uvp.0.000                          -> uvp.0.000.wav
UVPConvert --bitrate 96 uvp.0.000                      -> uvp.0.000.mp3, 96 kbit/s
UVPConvert --to wav --preset voice --rate 44100 uvp.0.000   louder, more even, 44.1 kHz WAV
UVPConvert --trim --normalize -o uvp.0.000 greeting.mp3
UVPConvert -i uvp.0.000 greeting.mp3                   show information only
```

Default output names: `uvp.0.000` → `uvp.0.000.wav` / `uvp.0.000.mp3`, `greeting.mp3` → `greeting.uvp` / `greeting.wav`. If the output would be the input file itself (e.g. WAV → WAV in the same folder), `-converted` is added to the name.

### General options

| Option | Meaning |
| --- | --- |
| `-t, --to <format>` | Target format: `auto`, `uvp`, `wav` or `mp3` |
| `-o, --output <file>` | Output file (only with a single input file) |
| `-d, --outdir <dir>` | Output folder (default: next to the input file) |
| `-y, --overwrite` | Overwrite existing output files |
| `-i, --info` | Only show information about the input files |
| `-q, --quiet` | Only print errors and warnings |
| `--gui [<file> ...]` | Open the graphical user interface (with these files) |
| `--cli` | Force the command line mode |
| `-h, --help` / `-V, --version` | Help / version |

### Input

Any WAV file (PCM 8/16/24/32 bit or float, any sample rate, mono or stereo) and any MP3 file (MPEG-1/2/2.5 Layer III, CBR or VBR, mono or stereo) is accepted; stereo is mixed down to mono.

| Option | Meaning |
| --- | --- |
| `--silence` | `uvp` input: decode pauses as digital silence instead of soft background noise |

### WAV and MP3 output

Output is always mono, WAV with 16 bit.

| Option | Meaning |
| --- | --- |
| `--rate <Hz>` | Sample rate (default: like the source; MP3 uses the nearest rate MP3 supports) |
| `--bitrate <kbit/s>` | MP3 bit rate, 8–320 (default 64; constant bit rate) |

### uvp output

Always the current G.722 variant at 16 kHz; other inputs are converted automatically.

| Option | Meaning |
| --- | --- |
| `--dtx[=<dBFS>]` | Store quiet parts as compact pause packets (default threshold -50 dBFS). Without this option all frames are stored as audio. |

### Sound options (all directions)

Processing is applied in this order:

| Option | Meaning |
| --- | --- |
| `--preset voice` | Highpass 100 Hz, compressor, normalize to -1 dBFS – louder, even speech |
| `--preset clean` | Highpass 80 Hz, lowpass 3800 Hz, noise gate, normalize to -1 dBFS – less hiss and crackle in announcements recorded by phone |
| `--trim[=<dBFS>]` | Cut silence at start and end (default -45 dBFS, 50 ms are kept) |
| `--highpass <Hz>` | Remove rumble and hum below `<Hz>` (24 dB/octave) |
| `--lowpass <Hz>` | Remove hiss above `<Hz>` (24 dB/octave) |
| `--bass <dB>[@<Hz>]` | Low shelf, default at 200 Hz, e.g. `--bass 3` or `--bass -2@150` |
| `--treble <dB>[@<Hz>]` | High shelf, default at 3000 Hz |
| `--eq <Hz>:<dB>[:<Q>]` | Peaking equalizer band, can be given several times, e.g. `--eq 2500:3:1.5` |
| `--gate[=<dBFS>]` | Noise gate: lowers background noise in pauses (default -50 dBFS) |
| `--compress[=<dBFS>[:<ratio>]]` | Evens out loud and soft parts (default -24 dBFS, 3:1) |
| `--gain <dB>` | Change the volume |
| `--normalize[=<dBFS>]` | Raise the peak level to `<dBFS>` (default -1) |
| `--fade <ms>`, `--fade-in <ms>`, `--fade-out <ms>` | Fade in and/or out |

Options given explicitly override the values of a preset.

## Putting an announcement back on the router

1. Convert the WAV or MP3 file, e.g. in the GUI with target format `uvp` and file name `uvp.0.000`, or `UVPConvert --trim --preset voice -o uvp.0.000 greeting.mp3`.
2. Enable the router storage (NAS) with network access (SMB).
3. Copy the file into the folder `FRITZ\voicebox` on the router storage. The file name is `uvp.<answering machine number>.000`, counting from 0 (first answering machine = `uvp.0.000`). Keep a copy of the original file.
4. Restart the router – the announcement files are only read at startup.
5. Check that the answering machine uses its own announcement and make a test call.

The router's user interface accepts announcements of up to 60 seconds; UVPConvert warns about longer files.

## File format

A `uvp` file has no header. It is a sequence of packets, each starting with one type byte:

| Type byte | Packet | Content |
| --- | --- | --- |
| `0x01`–`0xFA` | Audio | The byte is the payload length (one frame of audio) |
| `0xFB` | Pause | One byte follows: comfort noise level in -dBov; stands for one frame |

Two variants exist; UVPConvert detects them automatically:

| Variant | Audio packets | Frame | Support |
| --- | --- | --- | --- |
| G.722 (current) | 80 bytes, G.722 64 kbit/s, 16 kHz | 10 ms | read and write |
| Speex (older) | Speex narrowband frames, e.g. 38 bytes in mode 5 (15 kbit/s), 8 kHz | 20 ms | read only |

The decoder state continues across pauses. UVPConvert contains its own G.722 encoder and decoder (ITU-T G.722, 64 kbit/s mode) and uses libspeex for the older variant. New `uvp` files are always written in the current G.722 variant.

## Building

Requires a C++17 compiler and CMake 3.16 or newer.

```
cmake -S . -B build
cmake --build build --config Release
```

On Windows this builds `UVPConvert.exe` (GUI and command line in one console-subsystem program; the manifest prevents a console window when it is started from Explorer on Windows 11 24H2 / Server 2025 and later – on older Windows a console window may flash up briefly). Tested with MinGW-w64 (GCC 13); the project is also set up for Visual Studio 2019/2022. On Linux only the command line part is built.

## Roadmap

- More languages for the user interface (next release)

## Disclaimer / Haftungsausschluss

**Disclaimer:** This software is provided free of charge as a private, non-commercial project, WITHOUT ANY WARRANTY. Use it at your own risk and keep a copy of your original announcement files. Liability is limited to intent and gross negligence as far as the law allows; mandatory statutory liability remains unaffected.

**Haftungsausschluss:** Diese Software wird unentgeltlich als privates, nicht-kommerzielles Projekt bereitgestellt. Es wird keine Gewähr für Fehlerfreiheit, Eignung für einen bestimmten Zweck oder ununterbrochenen Betrieb übernommen; die Nutzung erfolgt auf eigenes Risiko. Bewahren Sie eine Kopie Ihrer ursprünglichen Ansagedateien auf. Der Autor haftet nur für Vorsatz und grobe Fahrlässigkeit (§§ 521, 523, 524 BGB). Zwingende gesetzliche Haftung bleibt unberührt. Ergänzend gelten die Abschnitte 15–17 der GNU GPL v3.

## License

GPL-3.0-or-later with additional terms (attribution according to section 7(b), marking of modified versions according to section 7(c)) – see [LICENSE](LICENSE) and [NOTICE](NOTICE).

UVPConvert includes third-party libraries (details in [NOTICE](NOTICE) and `third_party/`):

| Library | Used for | License |
| --- | --- | --- |
| [Speex](https://github.com/xiph/speex) 1.2.1 (libspeex), © Xiph.org Foundation and contributors | reading older `uvp` files | BSD-3-Clause |
| [minimp3](https://github.com/lieff/minimp3) by lieff | reading MP3 | CC0 1.0 (public domain) |
| [LAME](https://lame.sourceforge.io/) 3.100 (libmp3lame), © the LAME project | writing MP3 | LGPL-2.0-or-later |

LAME is linked statically. Its unmodified source code is part of this repository (`third_party/lame`), so the program can be rebuilt with a modified version of the library as the LGPL requires.

The compiled program also contains parts of the runtime libraries of the compiler (GCC runtime with the GCC Runtime Library Exception, mingw-w64 runtime) – see [NOTICE](NOTICE) and `licenses/`.

FRITZ!Box is a trademark of its respective owner. This project is not affiliated with or endorsed by the manufacturer.

fixsomebits is a private, non-commercial hobby project. Website: https://www.fixsomebits.net – Contact: info@fixsomebits.net
