# Cane for Lua

The [Lua Core](cane-core/README.md) evaluates Cane v2 skeletal animation in Lua 5.4. [Cane for TapTap Maker](../cane-urhox/README.md) displays its output in an UrhoX scene. Both use the existing JSON or `.cane2` export and its original atlas pages.

The Core uses the Lua standard library. It can run in a game, a standalone interpreter or tools that need evaluated animation without graphics. The adapter owns Maker resource access, native textures, materials, scene nodes and GPU buffers.
