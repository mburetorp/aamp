# aamp

aamp (An Accurate Module Player) is a portable module player built around custom accurate replayers and a custom high-framerate user interface. With a strong focus on correctness in every aspect, it aims to bring the best possible experience for playing your favorite tunes. It primarily supports classic PC tracker formats, as well as Amiga MOD files in various flavors.

<div align="center">

<p>
<img src="doc/screenshot0.png" alt="aamp screenshot" width="800">
<img src="doc/screenshot1.png" alt="aamp screenshot" width="800">
</p>

[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20FreeBSD%20%7C%20Linux-blue)]()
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

- Responsive GUI supporting both OpenGL and Vulkan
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

Tested on Windows, FreeBSD and Linux.

## Building

### Prerequisites

- **Windows:** Visual Studio 2026 and [Vulkan SDK](https://vulkan.lunarg.com/)
- **FreeBSD and Linux:** Clang or GCC and the development packages for SDL3, FreeType, OpenGL and Vulkan

### Build

The build tool is <https://github.com/mburetorp/bam> (fork of <https://github.com/matricks/bam> with bug fixes). Run all commands from the repository root. A Windows binary is included in `framework/tools/bam.exe`. On other platforms, use a system-installed `bam` or compile it from source.

* **Help:** `bam` (or `framework\tools\bam.exe` on Windows)
* **Check prerequisites:** `bam check=1`
* **Build release config:** `bam config=release`
* **Generate editor workspace:** `bam workspace=interactive` or `script\create-workspace.bat`

Build output goes to `.bam/<target>/<config>/exe/`.

### Package

Build a release package with `script/build-package.py`. Packages are written to `.workspace/package/` by default. Each run builds two variants: default (AVX2) and `-legacy-cpu` (SSE4).

On Windows, `script\build-package.bat` builds target `win-clang` which requires the Visual Studio LLVM tools. Running the Python script directly allows you to set the target manually, for example `--target win` for the MSVC toolchain or `--target win-clang` for the LLVM toolchain.

## Repository

The source repository is a Mercurial multi-repository (previously Subversion). The git repo is a flattened monorepo built from the source repo. The history is therefore merged, which can make commit messages look out of context.

## History

I started this project around 2000 - 2001 as a MOD player for DOS using Borland C++. After rewriting it for Windows using MSVC 5 or 6, I began adding XM, S3M and MTM support. I spent countless hours building test modules in DOS trackers trying to understand the replayer logic.

Version 1 was a text-based CLI application and version 2 introduced a custom graphical user interface using OpenGL. Version 3 is the first public release and while visually similar to version 2, it adds a Vulkan renderer, accurate support for IT and less common DOS tracker formats plus many other improvements.

See [CHANGELOG.md](CHANGELOG.md) for release notes.

## License

aamp is released under the Mozilla Public License 2.0. See [LICENSE](LICENSE). Third-party code in `framework/sdk` is covered by its own licenses. See [THIRD-PARTY-NOTICES.md](framework/sdk/THIRD-PARTY-NOTICES.md).

## Author

**Marcus Buretorp** - [GitHub](https://github.com/mburetorp), [LinkedIn](https://www.linkedin.com/in/marcus-buretorp-163494b)

## macOS port by Retroniks

AAMP 3.0.0 is available as a native Universal 2 macOS application (Intel x86-64 with SSE4.2 and Apple Silicon ARM64). Tested on a Mac Pro 5,1 and Mac Studio M1 Max. OpenGL and CoreAudio are supported. Required third-party dynamic libraries are included; Homebrew is not required for playback.

### Installation and first launch

Extract the release ZIP and move AAMP.app to Applications. Open it normally. The app is ad-hoc signed, not Developer ID signed or notarized. If Gatekeeper blocks it, use System Settings > Privacy & Security > Open Anyway after attempting to open it. Only approve software from a source you trust.

The original project and its license remain unchanged in attribution. This macOS port is based on upstream commit `24619027881c801dd66f4d7091056d6520a7ca50`. Third-party redistribution notices are included in the release archive. Other macOS versions and hardware have not been independently validated.

![AAMP aamp-macos-intel.png](docs/screenshots/aamp-macos-intel.png)


![AAMP on Apple Silicon](docs/screenshots/aamp-macos-arm64.png)


### Building the macOS port

Install Xcode Command Line Tools, Homebrew, Python 3 and pkg-config. Install dependencies with `brew install sdl3 freetype vulkan-loader vulkan-headers pkg-config`.

Build the author's BAM fork (commit `5bcd97390bd653ba8a12109cbc64a23c7d3463cf`) with `bash make_unix.sh`. Use the resulting BAM executable from the AAMP checkout:

- Intel: `bam target=nix config=release unit=gui option=arch:sse4`
- Apple Silicon: `bam target=nix config=release unit=gui`

Adapt the Homebrew paths in `framework/code/buildsystem/target/toolchain_nix.lua` to the host using `pkg-config --cflags --libs sdl3 freetype2 vulkan`. Run `.bam/nix/release/exe/aamp` from the repository root. These are development build instructions, not a complete Universal 2 packaging recipe.

### macOS build prerequisites

Install Xcode Command Line Tools, Homebrew, pkg-config, SDL3, FreeType, Vulkan headers and loader. Build BAM from https://github.com/mburetorp/bam (commit `5bcd97390bd653ba8a12109cbc64a23c7d3463cf`) using `make_unix.sh`.

From the AAMP repository root, with BAM on PATH:

```sh
brew install pkg-config sdl3 freetype vulkan-headers vulkan-loader
# Intel (SSE4.2)
bam target=nix config=release unit=gui option=arch:sse4
# Apple Silicon
bam target=nix config=release unit=gui
```

This software is based in part on the work of the FreeType Team.

### macOS bundle metadata

After assembling an existing Universal 2 `AAMP.app` and signing its nested binaries, run `script/macos-bundle-metadata.sh /path/to/AAMP.app` before creating the release ZIP. This installs the original AAMP icon, sets the 3.0.0 bundle version and refreshes the ad-hoc bundle signature without rebuilding the executable.

### macOS build

See [macOS build notes](docs/macos-build.md).
