# Changes of the fork

What FusionXT-Engine does differently from [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs).

## Platforms and build

* 64-bit Linux and Windows only. Android, the other ports and the 32-bit targets are removed.
* SDL3 is the platform layer of the builds.
* FFmpeg is optional and loaded at run time.

## Network and limits

* Protocol version 53. Clients and servers of Xash3D FWGS cannot connect to this engine and the other way round.
  Connecting to [GoldSrc servers](goldsrc-protocol-support.md) still works.
* 32768 entities, 16384 models, 128 predictable weapons with 16-bit weapon animations, 4096 light styles and 16-bit
  sentence numbers, see [Limits](limits.md).
* Game libraries must be built against the headers of this fork: `entity_state_t`, `weapon_data_t` and `clientdata_t` differ.
  Short messages which Half-Life SDK libraries write themselves (weapon animations, beams and entity lights) are widened
  by the server.

## Simulation

* `sv_fps` runs the game in fixed steps: -1 (default) is 60 in single player and one step per frame in multiplayer, 0 one
  step per frame, any other number that many steps. The client draws entities one step later and smooths between the steps.
* A second player can join a listen server.

## Maps and files

* [PXWM maps](game-data.md#maps) are loaded like BSP maps, also by the dedicated server, and listed with them.
* Maps and PXPK entries may be packed with LZ4; PXPK is mounted besides `pak` and `pk3`.
* A changed world is read again, and `maps/<name>.ent` patches work for PXWM maps too.
* Missing files no longer make the file system read a directory again for each of them.
* [JSON files](game-data.md#json-files) replace several text files of Half-Life.
* Skies may be PNG or KTX2 pictures.

## Sound and video

* FLAC, WAV with 24 and 32 bit; a missing file is searched in the other formats.
* Mouths follow the vowels of a recording (`s_mouth_open`), and the shape of the lips is given to the game.
* 2048 static sounds; a new one plays even when all channels are taken.
* `snd_muffle` muffles everything but local sounds.
* Movies are decoded and converted in threads of their own, pause with the game and play without sound when the sound is
  not wanted. The game gets the average colour of a picture (`AVI_GET_COLOR`), for the light of a screen.

## Client and menu

* The language of speech (`ui_voice_language`) can differ from the language of the texts.
* The version line names the game, SDL and the commits of game and engine (`game_commit`).
* Menu: [FusionXT-MainUI](https://github.com/hammermaps/FusionXT-MainUI) with an HTML menu, graphics quality pages and a
  3D player preview.

## Renderer interface

* `REF_API_VERSION` 21: movie pictures are written into pixel buffers, DDS textures can be uploaded with only their small
  mip levels first.
* The client renderer may light effects itself.
* Renderers and engine must come from the same build.

## Submodules

`3rdparty/mainui` and `masterserver` ([FusionXT-MasterServer](https://github.com/hammermaps/FusionXT-MasterServer)) point
to forks of this project.
