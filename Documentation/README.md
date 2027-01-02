# Engine documentation

## This fork

| Document | Content |
| -------- | ------- |
| [Changes of the fork](fork-changes.md) | what differs from Xash3D FWGS |
| [Building](building.md) | requirements, options, tests |
| [Game data](game-data.md) | maps, archives, JSON files, sound and video |
| [Limits](limits.md) | protocol and engine limits |

## Running games

| Document | Content |
| -------- | ------- |
| [gameinfo.txt](gameinfo.md) | keys of the game definition |
| [Environment variables](environment-variables.md) | |
| [HD textures](hd-textures.md) | replacements from `materials/` |
| [Bug compatibility](bug-compatibility.md) | `-bugcomp` flags |
| [Compatibility policy](compatibility-policy.md) | which games and interfaces come first |
| [GoldSrc servers](goldsrc-protocol-support.md) | joining GoldSrc and WON servers |
| [NAT bypass](nat-bypass-usage.md) | |

## Extensions

[Addon folders](extensions/addon-folders.md), [console scripting](extensions/console-scripting.md),
[entity tools](extensions/entity-tools.md), [expanded structures](extensions/expanded-common-structures.md),
[GoldSrc demos](extensions/goldsrc-demo-extensions.md), [input interface](extensions/input-interface.md),
[library naming](extensions/library-naming.md), [lit water](extensions/litwater.md), [MP3 loops](extensions/mp3-loops.md),
[native objects](extensions/native-object.md), [sounds.lst](extensions/sounds.lst.md),
[Steam broker](extensions/steam-broker.md), [XRCON](extensions/xrcon-protocol.md).

## Protocol

[Introduction](protocol/01-introduction.md), [connectionless messages](protocol/02-connectionless.md),
[netchan](protocol/03-netchan.md), [HTTP server list](protocol/http-server-list.md).

## Development

[Porting a mod](development/mod-porting-guide.md), [porting the engine](development/engine-porting-guide.md),
[minidumps](development/debugging-using-minidumps.md), [cross compiling with Wine](development/cross-compiling-for-windows-with-wine.md),
[Qt Creator](development/setting-up-qt-creator.md).

## Taken over from Xash3D FWGS

These documents come from upstream unchanged and have not been checked against this fork. Most mods they list ship
32-bit libraries only, which this engine cannot load.

[Supported mods](supported-mod-list.md), [unsupported mods](not-supported-mod-list-and-reasons-why.md),
[open source mods](opensource-mods.md), [touch controls](touch-controls.md), [musl](musl.md), [ports](ports.md),
[donate](donate.md).
