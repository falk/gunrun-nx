# Metal Slug XX

This is the Xbox 360 download version. Its program is translated ahead of time and runs on the ReXGlue runtime.

- `game/` our part of the game's program: wide picture, 60fps, options, training
- `engine/` our part of the runtime: shaders and HDR, for Direct3D 12 and Vulkan
- `menu/`, `shade/`, `attack/`, `capture/` the menu, shaders, Score attack and recorder of the other games, with the few
  differences XX needs
- `linux/`, `mac/`, `compat/` building for Linux, two scripts for a build on a Mac, and small headers for the compiler
- `game.cmake` adds `game/` and the folders it needs to the port's `CMakeLists.txt`
- `rexglue.patch` every line of the runtime that we changed
- `UPSTREAM.md` repairs taken over from newer versions of the runtime

## Where it belongs

Get [rexglue-MetalSlugXX](https://github.com/FluffyQuack/rexglue-MetalSlugXX) at the commit named in the first lines of
`rexglue.patch`, with its submodules. Put this folder into it as `xx/`, and apply the patch there. The head of `build.sh`
explains the rest, and [BUILDING.md](../docs/BUILDING.md#xx-on-a-mac) what is different on a Mac.

Not in here: our changes to the port's own folder, `metalslugxx/`. It has no licence of its own, and we want to ask first.
They are the places in the game that call the code in `game/`, so XX can't be built from this repository yet.

Also not in here: the translated program, which is made from your own copy, the finished recorder library, and the tables that
say how the scenery at the sides is put together. Without the tables the sides stay empty beyond the end of a level's map.

## Android

`android/build.sh` builds the same sources for a phone. Apply `android/rexglue-android.patch` after `rexglue.patch`. Our
changes to `metalslugxx/` are missing here too, so it can't be built from this repository alone. The app itself is in
`../android`: `GameXXActivity.java` and `XxFiles.java`.

## Licence

`rexglue.patch` changes files of ReXGlue, which are under the BSD 3-Clause licence
(`LICENSE-rexglue.txt`). `capture/encoders/faac` is FAAC, under the LGPL 2.1 or later. The menu, shader, Score attack and
recorder code comes from the other games and is under the GPL version 3, and so is the rest of our code here.
