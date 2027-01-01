# Which files belong in the ROM sets

If GunRun says something is missing, compare your zips with these lists. A current MAME set has all of these files. An older
set, or another version of a game, can have different ones.

- For 1 to 5 and X, GunRun looks at what is in a file and not at its name. A file with another name is fine if the checksum
  (CRC-32) is the same. 7-Zip shows it in the CRC column when you open the zip.
- Extra files in a zip don't matter.
- The zips can be split as in MAME: the four files of `neogeo.zip` don't have to be in every game's zip.
- Keep all the zips in one folder and don't unpack them.

Please don't ask where to get them.

## neogeo.zip: needed by 1 to 5, 2 Turbo and X

| File | CRC-32 |
|---|---|
| `000-lo.lo` | `5a86cff2` |
| `sfix.sfix` | `c2ea0cfd` |
| `sm1.sm1` | `94416d67` |
| `sp-s2.sp1` | `9036d879` |

Only for the home console setting (AES), one of these as well: `neo-epo.bin` (`d27a71f1`) or `neo-po.bin` (`16d0c132`).

## Metal Slug: mslug.zip

| File | CRC-32 |
|---|---|
| `201-c1.c1` | `72813676` |
| `201-c2.c2` | `96f62574` |
| `201-c3.c3` | `5121456a` |
| `201-c4.c4` | `f4ad59a3` |
| `201-m1.m1` | `c28b3253` |
| `201-p1.p1` | `08d8daa5` |
| `201-s1.s1` | `2f55958d` |
| `201-v1.v1` | `23d22ed1` |
| `201-v2.v2` | `472cf9db` |

## Metal Slug 2: mslug2.zip

| File | CRC-32 |
|---|---|
| `241-c1.c1` | `394b5e0d` |
| `241-c2.c2` | `e5806221` |
| `241-c3.c3` | `9f6bfa6f` |
| `241-c4.c4` | `7d3e306f` |
| `241-m1.m1` | `94520ebd` |
| `241-p1.p1` | `2a53c5da` |
| `241-p2.sp2` | `38883f44` |
| `241-s1.s1` | `f3d32f0f` |
| `241-v1.v1` | `99ec20e8` |
| `241-v2.v2` | `ecb16799` |

## Metal Slug 2 Turbo: mslug2t.zip

| File | CRC-32 |
|---|---|
| `941-p1.p1` | `df5d6fbc` |

Everything else comes from Metal Slug 2, so keep `mslug2.zip` in the same folder, or have its files in this zip too.

## Metal Slug X: mslugx.zip

| File | CRC-32 |
|---|---|
| `250-c1.bin` | `09a52c6f` |
| `250-c2.bin` | `31679821` |
| `250-c3.bin` | `fd602019` |
| `250-c4.bin` | `31354513` |
| `250-c5.bin` | `a4b56124` |
| `250-c6.bin` | `83e3e69d` |
| `250-m1.bin` | `fd42a842` |
| `250-p1.bin` | `81f1f60b` |
| `250-p2.bin` | `1fda2e12` |
| `250-s1.bin` | `fb6f441d` |
| `250-v1.bin` | `c79ede73` |
| `250-v2.bin` | `ea9aabe1` |
| `250-v3.bin` | `2ca65102` |

## Metal Slug 3: mslug3.zip

| File | CRC-32 |
|---|---|
| `256-c1.c1` | `5a79c34e` |
| `256-c2.c2` | `944c362c` |
| `256-c3.c3` | `6e69d36f` |
| `256-c4.c4` | `b755b4eb` |
| `256-c5.c5` | `7aacab47` |
| `256-c6.c6` | `c698fd5d` |
| `256-c7.c7` | `cfceddd2` |
| `256-c8.c8` | `4d9be34c` |
| `256-m1.m1` | `eaeec116` |
| `256-pg1.p1` | `b07edfd5` |
| `256-pg2.p2` | `6097c26b` |
| `256-v1.v1` | `f2690241` |
| `256-v2.v2` | `7e2a10bd` |
| `256-v3.v3` | `0eaec17c` |
| `256-v4.v4` | `9b4b22d4` |
| `neo-sma` | `9cd55736` |

## Metal Slug 4: mslug4.zip

| File | CRC-32 |
|---|---|
| `263-c1.c1` | `84865f8a` |
| `263-c2.c2` | `81df97f2` |
| `263-c3.c3` | `1a343323` |
| `263-c4.c4` | `942cfb44` |
| `263-c5.c5` | `a748854f` |
| `263-c6.c6` | `5c8ba116` |
| `263-m1.m1` | `46ac8228` |
| `263-p1.p1` | `27e4def3` |
| `263-p2.sp2` | `fdb7aed8` |
| `263-v1.v1` | `01e9b9cd` |
| `263-v2.v2` | `4ab2bf81` |

## Metal Slug 5: mslug5.zip

| File | CRC-32 |
|---|---|
| `268-c1c.c1` | `ab7c389a` |
| `268-c2c.c2` | `3560881b` |
| `268-c3c.c3` | `3af955ea` |
| `268-c4c.c4` | `c329c373` |
| `268-c5c.c5` | `959c8177` |
| `268-c6c.c6` | `010a831b` |
| `268-c7c.c7` | `6d72a969` |
| `268-c8c.c8` | `551d720e` |
| `268-m1.m1` | `4a5a6e0e` |
| `268-p1cr.p1` | `d0466792` |
| `268-p2cr.p2` | `fbf6b61e` |
| `268-v1c.v1` | `ae31d60c` |
| `268-v2c.v2` | `c40613ed` |

## Metal Slug 6: mslug6.zip

| File | CRC-32 |
|---|---|
| `ax3001m01.mrom1` | `e56417ee` |
| `ax3001p01.fmem1` | `af67dbce` |
| `ax3002m01.mrom2` | `1be3bbc1` |
| `ax3003m01.mrom3` | `4fe37370` |
| `ax3004m01.mrom4` | `2f4c4c6f` |
| `bios0.ic23` | `719b2b0b` |

`bios0.ic23` can also be in `awbios.zip` in the same folder.

## Metal Slug XX

The Xbox 360 download version (XBLA), usually named `Metal Slug XX (World) (XBLA)`. Two builds of it work, from 10 and 22
February 2010. They have the same size, so compare the SHA-1 of `default.xex`:

| | `default.xex`, SHA-1 | Built on |
|---|---|---|
| Works | `7270c76955ca66100d79d1bcb0fe0e5e91340da0` | 2010-02-22 |
| Works, needs GunRun 1.0.2 or newer | `213ae150bc926b09603886906c8964a36aec20d6` | 2010-02-10 |

With any other build, the launcher tells you that it's a different one. Any of these forms works:

- the package as the console has it: one file with a long name, such as `6F367CCC...` or `58410972000D0000`
- a zip or 7z with that file in it
- the folder with the unpacked files: `default.xex` and a `media` folder next to it, also as a zip

The versions for other systems, like PSP and Steam, don't work. GunRun can't open rar files, so unpack those first.

## If your games are .neo files

A `.neo` file holds a whole cartridge in one file. GunRun doesn't read it, but `tools/neo.py` in the source code makes
the zips from your files, for 1 to 4 and X, not for 5:

    python tools/neo.py FOLDER-WITH-NEO-FILES ROMS-FOLDER

You need Python 3.12 or newer and a C++ compiler (`clang++` or `g++`). Every chip is compared with the lists above. If
one differs, it is another version of the game, and no zip is written. `neogeo.zip` and 2 Turbo's program aren't in
these files, so you need them as well.
