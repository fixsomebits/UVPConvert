# Changelog

All notable changes to this project are documented in this file. The format
is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the
project follows [Semantic Versioning](https://semver.org/).

## [1.3.0] – 2026-12-30

### Added
- Language selection at the top right of the window: *Automatic* (Windows display language), *Deutsch* or
  *English*. The choice is switched immediately and kept for the next start.

### Changed
- The window fits on small screens and with high scaling: with 150 % on a 1920x1080 screen, *Convert* and some options were outside the screen.
- *Overwrite* no longer replaces another input file or a result of the same run (e.g. `a.wav` from two folders with one output folder); this is reported as an error.
- Values of options that are switched off are no longer checked.

### Fixed
- `uvp` output with compact pauses failed for files that contain only silence.
- Large files that are not audio files (e.g. videos in an added folder) are skipped without being read completely; too little memory ends with an error message instead of a crash.
- Write errors at the very end of a file (e.g. disk full) are reported.
- Extremely loud samples in float WAV files could change their sign instead of being clipped.

## [1.2.9] – 2026-12-22

### Changed
- About dialog: project page, website and e-mail address are clickable links.

## [1.2.8] – 2026-12-21

First release.
