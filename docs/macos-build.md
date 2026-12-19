# Building AAMP on macOS

The port uses native Clang, SDL3, FreeType, Vulkan headers/loader and the author's BAM fork. Tested on macOS Sequoia, Intel Mac Pro 5,1 and Apple M1 Max.

Install Xcode command-line tools and native Homebrew dependencies: `brew install sdl3 freetype vulkan-headers vulkan-loader pkg-config`. Use the native Homebrew prefix for your architecture.

Build BAM from https://github.com/mburetorp/bam (tested commit `5bcd97390bd653ba8a12109cbc64a23c7d3463cf`) following its build instructions. Put its executable on PATH.

Clone https://github.com/Retroniks/aamp and check out `macos-intel`.

Intel (SSE4.2, including Westmere):

```sh
bam target=nix config=release unit=gui option=arch:sse4
```

Apple Silicon (native arm64 shell):

```sh
bam target=nix config=release unit=gui
```

Run the resulting GUI executable from the repository root so `source/data` is available. The tested renderer is OpenGL; audio uses CoreAudio via SDL.

## Distribution

The public Universal 2 bundle combines native x86_64 and arm64 executables using `lipo`, includes architecture-specific runtime libraries under `Contents/Frameworks`, and uses relative install names. The launcher selects the bundled resources working directory. Preserve the upstream data and license notices. Apply `script/macos-bundle-metadata.sh /path/to/AAMP.app` to the assembled bundle for the original icon and version metadata, then verify with `codesign --verify --deep --strict` and `lipo -archs` on `Contents/MacOS/aamp-bin`. The released bundle is ad-hoc signed, not notarized.

This describes the tested native build and bundle layout; complete automated assembly from clean checkout is not yet provided.

Release: https://github.com/Retroniks/aamp/releases/tag/v3.0.0-macos
