# Building

The build system is [Waf](https://waf.io/book/). Clone with submodules; GitHub's ZIP archives do not contain them.

```sh
git clone --recursive https://github.com/hammermaps/FusionXT-Engine
```

## Requirements

* A C and C++ compiler for 64 bit, Python 3 and Git.
* SDL3.
* The Vulkan headers (or `VULKAN_SDK`) for `ref_vk`.
* Optional: FFmpeg for videos.

With `--enable-bundled-deps` the codec libraries (Opus, Ogg, Vorbis, FreeType and so on) are built from `3rdparty/`.

## Linux

```sh
./waf configure --enable-bundled-deps --use-sdl3
./waf build
./waf install --destdir=/path/to/output
```

An SDL3 which is not installed in the system is given with `--sdl2 <prefix>`; the option has its name for historical
reasons. Videos need `--enable-ffmpeg --enable-ffmpeg-dlopen --ffmpeg-dir <prefix>`.

## Windows

With Visual Studio, SDL3 and Python installed:

```bat
waf configure --enable-bundled-deps --use-sdl3 --sdl2=c:\path\to\SDL3
waf build
waf install --destdir=c:\path\to\output
```

`scripts/gha/` has what the continuous integration does.

## Inside the FusionXT repository

`scripts/build_xash3d.sh` configures and builds with these options and takes SDL3 and FFmpeg from `build/`, if
`scripts/build_sdl3.sh` and `scripts/build_ffmpeg.sh` have built them. `BUILD_DEDICATED=1` builds the dedicated server.
`scripts/stage_engine.sh <folder>` copies the engine with its libraries.

## Options

| Option | Effect |
| ------ | ------ |
| `-d`, `--dedicated` | only the dedicated server |
| `--enable-dedicated` | the dedicated server besides the client |
| `--enable-all-renderers` | every renderer |
| `--enable-utils` | the tools in `utils/` |
| `--enable-tests` | unit tests, run with `./waf --alltests` |
| `--disable-werror` | warnings do not stop the build |

`./waf --help` lists all options. The tests need no game assets.
