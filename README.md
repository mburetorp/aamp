# aamp

aamp (An Accurate Module Player) is a portable module player built around custom accurate replayers and a custom high-framerate user interface. With a strong focus on correctness in every aspect, it aims to bring the best possible experience for playing your favorite tunes. It primarily supports classic PC tracker formats, as well as Amiga MOD files in various flavors.

<div align="center">

<p>
<img src="doc/screenshot0.png" alt="aamp screenshot" width="800">
<img src="doc/screenshot1.png" alt="aamp screenshot" width="800">
</p>

[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20FreeBSD%20%7C%20Linux-blue)]()
[![License: MPL 2.0](https://img.shields.io/badge/License-MPL%202.0-brightgreen.svg)](LICENSE)

</div>

## Features

### Formats and Playback

- Support for 12 tracker formats with custom replayers (see [full list](#supported-formats))
- Support for WAV, MP3 and FLAC audio files through miniaudio
- Support for subsongs common in video game modules
- Direct playback from ZIP archives
- Command-line version for playback and rendering

### Audio and Exporting

- Built-in brickwall limiter to prevent clipping, with optional auto volume that lowers the volume when the limiter is pushed
- Export playlist to ZIP archive
- Render playlist to WAV with optional loudness normalization (ITU-R BS.1770-4 / EBU R128)
- Render channels (stems) to WAV

### Interface and Visuals

- Responsive GUI supporting OpenGL, Vulkan and Metal
- Dedicated playlist for favorite songs
- GUI styles inspired by Fasttracker II, Impulse Tracker and Digitrakker
- Custom GUI styles with user-defined colors and fonts
- Live pattern view with notes, instrument numbers, volume column and effects
- Visualization modes from level meters to retro pixel effects

### Code Quality

- No C++ warnings with /W4 in Visual Studio and -Wall in Clang and GCC
- No static analyzer warnings in Visual Studio
- No Clang address, thread and undefined behavior sanitizer errors

## Supported Formats

- MOD (Protracker / NoiseTracker / The Ultimate Soundtracker / FastTracker and more)
- XM (Fasttracker II)
- STM (Scream Tracker 2)
- S3M (Scream Tracker 3)
- IT (Impulse Tracker)
- MTM (MultiTracker)
- 669 (Composer 669 / Unis669)
- PTM (PolyTracker)
- MDL (Digitrakker)
- ULT (Ultra Tracker)
- DMF (X-Tracker)
- PSM (Epic MegaGames MASI)
  - Epic Pinball, Extreme Pinball, Jazz Jackrabbit, One Must Fall: 2097 and Silverball (Sinaria is not supported)

## Platforms

Tested on Windows, macOS, FreeBSD and Linux.

## Building

### Prerequisites

- **Windows:** Visual Studio 2026 and [Vulkan SDK](https://vulkan.lunarg.com/)
- **FreeBSD and Linux:** Clang or GCC and the development packages for SDL3, FreeType, OpenGL and Vulkan
- **macOS:** Xcode Command Line Tools, pkg-config, SDL3 and FreeType

### Build

The build tool is <https://github.com/mburetorp/bam> (fork of <https://github.com/matricks/bam> with bug fixes). Run all commands from the repository root. A Windows binary is included in `framework/tools/bam.exe`. On other platforms, use a system-installed `bam` or compile it from source.

* **Help:** `bam` (or `framework\tools\bam.exe` on Windows)
* **Check prerequisites:** `bam check=1 unit=gui`
* **Build release config:** `bam config=release unit=gui`
* **Generate editor workspace:** `bam workspace=interactive` or `script\create-workspace.bat`

To build the command-line application use `unit=cli` or `unit=cli,gui` instead.

Build output goes to `.bam/<target>/<config>/exe/`.

### Package

Build a release package with `script/build-package.py`. Packages are written to `.workspace/package/` by default and are named after the version and platform. On AMD64 architecture each run builds two variants: default (AVX2) and `-legacy-cpu` (SSE4). On macOS there is only one build which is packaged as `aamp.app`.

On Windows, `script\build-package.bat` builds target `win-clang` which requires the Visual Studio LLVM tools. Running the Python script directly allows you to set the target manually, for example `--target win` for the MSVC toolchain or `--target win-clang` for the LLVM toolchain.

## Repository

The source repository is a Mercurial multi-repository (previously Subversion). The git repo is a flattened monorepo built from the source repo. The history is therefore merged, which can make commit messages look out of context. Pull requests on GitHub cannot be merged because of this.

## History

I started this project around 2000 - 2001 as a MOD player for DOS using Borland C++. After rewriting it for Windows using MSVC 5 or 6, I began adding XM, S3M and MTM support. I spent countless hours building test modules in DOS trackers trying to understand the replayer logic.

Version 1 was a text-based CLI application and version 2 introduced a custom graphical user interface using OpenGL. Version 3 is the first public release and while visually similar to version 2, it adds a Vulkan renderer, accurate support for IT and less common DOS tracker formats plus many other improvements.

See [CHANGELOG.md](CHANGELOG.md) for release notes.

## License

aamp is released under the Mozilla Public License 2.0. See [LICENSE](LICENSE). Third-party code in `framework/sdk` is covered by its own licenses. See [THIRD-PARTY-NOTICES.md](framework/sdk/THIRD-PARTY-NOTICES.md).

## Author

**Marcus Buretorp** - [GitHub](https://github.com/mburetorp), [LinkedIn](https://www.linkedin.com/in/marcus-buretorp-163494b)

## Contributors

**[Retroniks](https://github.com/Retroniks)** - Original macOS port