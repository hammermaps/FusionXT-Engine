# FusionXT-Engine

The engine of [FusionXT](https://github.com/hammermaps/FusionXT), a toolkit and mod framework for Half-Life 1 style games.
It is a fork of [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs), which is in turn a fork of the
[Xash3D engine](https://www.moddb.com/engines/xash3d-engine) by Uncle Mike, and keeps following its changes.

> [!IMPORTANT]
> This is not an official Xash3D FWGS build. Report problems of this fork here, not to FWGS. The network protocol differs
> (version 53), so this engine and Xash3D FWGS cannot play together.

## Differences from Xash3D FWGS

* **64 bit only.** Linux and Windows; Android, the other ports and all 32-bit targets are removed.
* **SDL3** is the platform layer of the builds.
* **PXWM maps** besides BSP maps, **PXPK** archives and **LZ4** packed maps.
* **Higher limits:** 32768 entities, 16384 models, 128 weapons, 4096 light styles, 2048 static sounds.
* **Fixed simulation steps** (`sv_fps`) with smooth movement between them.
* **Video** with FFmpeg, decoded in threads; **FLAC** and WAV with 24 and 32 bit; PNG and KTX2 skies.
* **JSON** instead of the text files of Half-Life for sentences, screen texts, music tracks and HUD sprite lists.

The full list is in [Changes of the fork](Documentation/fork-changes.md).

## Renderers

| Library | Renderer | Built by default |
| ------- | -------- | ---------------- |
| `ref_gl` | OpenGL | yes |
| `ref_vk` | Vulkan, with ray tracing, work of [w23](https://github.com/w23/xash3d-fwgs) | yes, needs the Vulkan headers |
| `ref_soft` | software | no |

The game renderer of FusionXT lives in its client library, uses OpenGL and needs `ref_gl`.

## Building

The usual way is to build from the FusionXT repository, which has this engine as `xash3d/`:

```sh
scripts/build_sdl3.sh       # SDL3 with all drivers, once
scripts/build_ffmpeg.sh     # FFmpeg for videos, once, optional
scripts/build_xash3d.sh     # the engine
```

To build the engine on its own, see [Building](Documentation/building.md).

## Running

The engine needs a game folder and 64-bit game libraries. `valve/` of Half-Life provides the game data; the libraries of
the Steam release are 32 bit and cannot be loaded, build them from [hlsdk-portable](https://github.com/FWGS/hlsdk-portable)
(in FusionXT: `scripts/build_hlsdk.sh`).

```sh
./xash3d -game fusionxt -dev 1 -log
```

`-help` lists the command line options.

## Documentation

See the [index](Documentation/README.md). The documentation of the game and its tools is in the FusionXT repository.

## Contributing and security

[CONTRIBUTING.md](CONTRIBUTING.md) and [SECURITY.md](SECURITY.md).

## License and credits

GPL-3.0-or-later for the engine, as marked in the source files; bundled libraries keep their own licenses. The engine is
the work of Uncle Mike, the [FWGS team](https://github.com/FWGS/xash3d-fwgs) and their contributors, the Vulkan renderer
of w23 and their contributors. If you want to support the people behind Xash3D FWGS, see
[Documentation/donate.md](Documentation/donate.md).
