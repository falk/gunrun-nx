# Metal Slug 6 on Android (experimental)

The app has the PC's player. What a phone needs is in `../player`, behind `SLUG_PHONE`, and `../android.sh` builds it for
`arm64-v8a`. It is only compiled so far: nobody has run it on a phone.

You need the folder as `../README.md` describes it, with the translated game, the Android NDK 26, SDL 3 for `arm64-v8a`
and the other games' video encoders built for Android (`libvideo_encoders.a`):

    SYSTEM=android MS6_NDK=... SDL=... ENCODERS=... SLUG=<this repository> ms6/build.sh OUT

`OUT` then has `libmslug6.so`, `libms6core.so` and `libms6_game.so`. Put them beside the other libraries and run
`tools/android_apk.py`.

The translated code is made from your ROMs: keep it, and the app, to yourself.

`ms6android.cpp` and `ms6menu.*` are an earlier, smaller player that the app no longer uses. `generator.patch` and
`seeds.txt` are an earlier way to translate the game.
