# Game data

What the engine reads differently from or besides Xash3D FWGS.

## Maps

| File | Content |
| ---- | ------- |
| `maps/<name>.bsp` | BSP maps as before; may be an LZ4 container |
| `maps/<name>.pxwm` | the world format of FusionXT |
| `maps/<name>.ent` | replaces the entities of either |

If a `.bsp` and a `.pxwm` of the same name exist, the `.bsp` is loaded. The format is read by `common/worldformat/`;
the maps are made by the compilers in the FusionXT repository.

## Archives

* `.pxpak` (`PXPK`, version 1): CRC32 per entry; entries stored or compressed with zlib or LZ4. Mounted with `pak` and
  `pk3` (`filesystem/pxpak.c`).
* `PXLZ` is the LZ4 container of maps and entries (`common/lz4_container.h`, `filesystem/lz4file.c`). Only the file
  system unpacks it, everything else sees the plain data.

## JSON files

These replace text files of Half-Life; the text files are not read instead.

| JSON file | Replaces |
| --------- | -------- |
| `sound/sentences.json` | `sound/sentences.txt` |
| `titles.json` | `titles.txt` |
| `media/cdaudio.json` | the list of music tracks |
| `sprites/hud.json`, `sprites/weapon_<name>.json` | HUD sprite lists (read by the game library) |

```json
{ "sentences": { "HG_ALERT0": "hgrunt/clik(p120) squad!, we got hostiles" } }
```

```json
{ "messages": { "MY_TEXT": { "text": "First line", "position": [ -1, 0.7 ], "color": [ 100, 100, 100 ],
	"color2": [ 240, 110, 0 ], "effect": 2, "fadein": 0.01, "fadeout": 1.5, "holdtime": 3.5, "fxtime": 0.25 } } }
```

```json
{ "tracks": [ "", "Half-Life01.mp3" ] }
```

In `titles.json` a value which is left out is 0. The place of a name in `tracks` is the track number; a name is looked up
in `media/`, one starting with `/` is a path of its own and `""` is silence. The FusionXT repository converts the text
files with `scripts/txt_to_json.py`.

Other files keep their formats, for example `gameinfo.txt`, `delta.lst` and [`scripts/sounds.lst`](extensions/sounds.lst.md).

## Sound

`wav` (8, 16, 24, 32 bit and float), `mp3`, `ogg` (Vorbis), `opus` and `flac`. If the named file does not exist, the
other formats are tried.

## Images

Besides the formats of Xash3D FWGS (`dds`, `tga`, `png`, `bmp`, `ktx2` and the formats of Half-Life), skies may be `png`
or `ktx2`.

## Video

With FFmpeg; which formats play depends on the FFmpeg build. FusionXT builds an LGPL FFmpeg with decoders only.
