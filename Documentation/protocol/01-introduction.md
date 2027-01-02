# FusionXT-Engine protocol support

FusionXT-Engine supports these network protocols:
* Version 53, the protocol of this fork. It is version 49 of Xash3D FWGS with wider fields (entities, models, weapons,
  weapon animations, sentences, light styles), so the two do not connect to each other.
* GoldSrc version 48, used in current Steam GoldSource version.
* GoldSrc WON versions 46 and 45, used in pre-Steam Half-Life 1.1.x.x releases.
* Quake version 15, only used for demo playback for Quake Wrapper mod.

On the server side only version 53 is supported; the `gsmrf` bugcomp mode converts GoldSrc 48 messages which some mods
write directly.

The following documents only cover version 53.
