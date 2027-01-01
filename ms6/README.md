# Metal Slug 6

Metal Slug 6 ran on the Atomiswave, not the Neo Geo. Its program is translated ahead of time. Graphics and sound come from
a fork of Flycast.

- `core/` what we added to the emulator core: wide picture, 60fps, the sides of still pictures
- `player/` the program with the window, the menu and the sound
- `flycast.patch` every line of the fork that we changed
- `build.sh`, `linux.sh`, `linux.cmake`, `mac.sh`, `android.sh` building

## Where it belongs

Get [Dolphin Blue - Recomp](https://github.com/PocketLucho/Dolphin-Blue---Recomp) at the commit named in the first line
of `flycast.patch`, with its submodules. Put this folder into it as `ms6/`, and apply the patch there. The head of
`build.sh` lists what else it needs. The folders it expects can be set by environment variables.

The translated program is made from your own `mslug6.zip` with the translator in that project. It is not in here, and the
script we used to run it isn't yet either. On a Mac, `tools/mac_six.py` does all of this.

## Licence

`flycast.patch` changes files of Flycast and of the fork, so it is under their licence, the GNU GPL version 2
(`LICENSE-Flycast.txt`). Most of those files say "or any later version". `core/` and `player/` are ours. The player uses
the menu shared with the other games and is under the GPL version 3.
