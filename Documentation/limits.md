# Limits

The values of a default build; `--low-memory-mode` lowers several of them. The sources are `engine/common/protocol.h` and
`filesystem/gameinfo.c`.

| Limit | Value |
| ----- | ----- |
| Protocol version | 53 |
| Entities | 32768 (`max_edicts` of `gameinfo.txt`, 64 or more, 1200 if left out) |
| Models | 16384 |
| Sounds | 2048 |
| Sentence numbers | 16 bit |
| Static sound channels | 2048 |
| Events | 1024 |
| Predictable weapons | 128 |
| User messages | 197 |
| Light styles | 4096 (the faces of a BSP30 map store one byte, and style 255 means unused) |
| Dynamic lights | 32, and 128 entity lights |
| Decals rendered per level | 4096 |
| Temporary entities | `max_tempents`, 300 to 2048 |
| Beams | `max_beams`, 64 to 512 |
| Particles | `max_particles`, 1024 to 131072 |

Game messages send entity and model numbers as signed 16-bit values, which bounds how far these can grow. BSP30 maps keep
the limits of their format.
