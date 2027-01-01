// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the games of the app and the files each reads from the player's sets. A file is known by its
// checksum (CRC-32), as on the PC (docs/ROMS.md, where these come from): sets of different ages name the same file
// 201-p1.p1 or 201-p1.bin. It is stored under the name the program opens. No Android in here: tests/test_android_games
// runs it on a PC.
package local.gunrun;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

final class Games {
    static final class Game {
        final String id, title; // (id: the library lib<id>.so, the folder games/<id> and the set <id>.zip)
        final String[] files; // name, CRC-32, name, CRC-32 ...
        Game(String id, String title, String... files) {
            this.id = id;
            this.title = title;
            this.files = files;
        }
    }

    // neogeo.zip, for every game: games/bios
    static final String[] BIOS = {
        "000-lo.lo", "5a86cff2", "sfix.sfix", "c2ea0cfd", "sm1.sm1", "94416d67", "sp-s2.sp1", "9036d879"};

    // The home console's system ROM (neogeo.zip as well): one of them, only for the setting Machine
    static final String[] CONSOLE = {"neo-epo.bin", "d27a71f1", "neo-po.bin", "16d0c132"};

    static final Game[] ALL = {
        new Game("mslug", "Metal Slug", "201-c1.c1", "72813676", "201-c2.c2", "96f62574", "201-c3.c3", "5121456a",
            "201-c4.c4", "f4ad59a3", "201-m1.m1", "c28b3253", "201-p1.p1", "08d8daa5", "201-s1.s1", "2f55958d",
            "201-v1.v1", "23d22ed1", "201-v2.v2", "472cf9db"),
        new Game("mslug2", "Metal Slug 2", "241-c1.c1", "394b5e0d", "241-c2.c2", "e5806221", "241-c3.c3", "9f6bfa6f",
            "241-c4.c4", "7d3e306f", "241-m1.m1", "94520ebd", "241-p1.p1", "2a53c5da", "241-p2.sp2", "38883f44",
            "241-s1.s1", "f3d32f0f", "241-v1.v1", "99ec20e8", "241-v2.v2", "ecb16799"),
        // (only its program is its own, 941-p1.p1: the rest is read from Metal Slug 2, see path)
        new Game("mslug2t", "Metal Slug 2 Turbo", "241-c1.c1", "394b5e0d", "241-c2.c2", "e5806221", "241-c3.c3", "9f6bfa6f",
            "241-c4.c4", "7d3e306f", "241-m1.m1", "94520ebd", "241-p1.p1", "df5d6fbc", "241-p2.sp2", "38883f44",
            "241-s1.s1", "f3d32f0f", "241-v1.v1", "99ec20e8", "241-v2.v2", "ecb16799"),
        new Game("mslugx", "Metal Slug X", "250-c1.bin", "09a52c6f", "250-c2.bin", "31679821", "250-c3.bin", "fd602019",
            "250-c4.bin", "31354513", "250-c5.bin", "a4b56124", "250-c6.bin", "83e3e69d", "250-m1.bin", "fd42a842",
            "250-p1.bin", "81f1f60b", "250-p2.bin", "1fda2e12", "250-s1.bin", "fb6f441d", "250-v1.bin", "c79ede73",
            "250-v2.bin", "ea9aabe1", "250-v3.bin", "2ca65102"),
        new Game("mslug3", "Metal Slug 3",
            "256-c1.c1", "5a79c34e",
            "256-c2.c2", "944c362c",
            "256-c3.c3", "6e69d36f",
            "256-c4.c4", "b755b4eb",
            "256-c5.c5", "7aacab47",
            "256-c6.c6", "c698fd5d",
            "256-c7.c7", "cfceddd2",
            "256-c8.c8", "4d9be34c",
            "256-m1.m1", "eaeec116",
            "256-pg1.p1", "b07edfd5",
            "256-pg2.p2", "6097c26b",
            "256-v1.v1", "f2690241",
            "256-v2.v2", "7e2a10bd",
            "256-v3.v3", "0eaec17c",
            "256-v4.v4", "9b4b22d4",
            "neo-sma", "9cd55736"),
        new Game("mslug4", "Metal Slug 4",
            "263-c1.c1", "84865f8a",
            "263-c2.c2", "81df97f2",
            "263-c3.c3", "1a343323",
            "263-c4.c4", "942cfb44",
            "263-c5.c5", "a748854f",
            "263-c6.c6", "5c8ba116",
            "263-m1.m1", "46ac8228",
            "263-p1.p1", "27e4def3",
            "263-p2.sp2", "fdb7aed8",
            "263-v1.v1", "01e9b9cd",
            "263-v2.v2", "4ab2bf81"),
        new Game("mslug5", "Metal Slug 5",
            "268-c1c.c1", "ab7c389a",
            "268-c2c.c2", "3560881b",
            "268-c3c.c3", "3af955ea",
            "268-c4c.c4", "c329c373",
            "268-c5c.c5", "959c8177",
            "268-c6c.c6", "010a831b",
            "268-c7c.c7", "6d72a969",
            "268-c8c.c8", "551d720e",
            "268-m1.m1", "4a5a6e0e",
            "268-p1cr.p1", "d0466792",
            "268-p2cr.p2", "fbf6b61e",
            "268-v1c.v1", "ae31d60c",
            "268-v2c.v2", "c40613ed"),
        // An Atomiswave board, not a Neo Geo: bios0.ic23 is awbios.zip's, and the player's files are put back into one
        // zip for the core (Game6Activity)
        new Game("mslug6", "Metal Slug 6",
            "ax3001p01.fmem1", "af67dbce",
            "ax3001m01.mrom1", "e56417ee",
            "ax3002m01.mrom2", "1be3bbc1",
            "ax3003m01.mrom3", "4fe37370",
            "ax3004m01.mrom4", "2f4c4c6f",
            "bios0.ic23", "719b2b0b"),
        // The Xbox 360's, not known by checksums: XxFiles unpacks it, and this file comes last
        new Game("mslugxx", "Metal Slug XX", "game/default.xex", "-"),
    };

    // 3, 4 and 5 run on the other engine (games345), with SDL 3
    static boolean newEngine(Game g) {
        return g.id.equals("mslug3") || g.id.equals("mslug4") || g.id.equals("mslug5");
    }

    static boolean neoGeo(Game g) {
        return !g.id.equals("mslug6") && !xx(g);
    }

    static boolean xx(Game g) {
        return g.id.equals("mslugxx");
    }

    // When it came out
    static int year(Game g) {
        int[] years = {1996, 1998, 2006, 1999, 2000, 2002, 2003, 2006, 2010};
        return years[Arrays.asList(ALL).indexOf(g)];
    }

    static Game byId(String id) {
        for (Game g : ALL)
            if (g.id.equals(id))
                return g;
        return null;
    }

    // The settings, saves and scores. 2 and 2 Turbo are one game with two versions, as on the PC
    static File home(File games, Game g) {
        return new File(games, g.id.equals("mslug2t") ? "mslug2" : g.id);
    }
    static File roms(File games, Game g) {
        return xx(g) ? home(games, g) : new File(new File(games, g.id), "files");
    }
    // Where a game finds a file: 2 Turbo's pictures and sounds are Metal Slug 2's
    static File path(File games, Game g, int i) {
        if (g.id.equals("mslug2t") && !g.files[i + 1].equals("df5d6fbc"))
            g = byId("mslug2");
        return new File(roms(games, g), g.files[i]);
    }
    static File bios(File games) {
        return new File(games, "bios");
    }

    // Where a file with this checksum belongs; null: no game here reads it
    static File place(File games, long crc) {
        String c = String.format(Locale.ROOT, "%08x", crc & 0xFFFFFFFFL);
        for (int i = 0; i < BIOS.length; i += 2)
            if (BIOS[i + 1].equals(c))
                return new File(bios(games), BIOS[i]);
        for (int i = 0; i < CONSOLE.length; i += 2)
            if (CONSOLE[i + 1].equals(c))
                return new File(bios(games), CONSOLE[i]);
        for (Game g : ALL)
            for (int i = 0; i < g.files.length; i += 2)
                if (g.files[i + 1].equals(c))
                    return path(games, g, i);
        return null;
    }

    private static void missing(File dir, String[] files, List<String> out) {
        for (int i = 0; i < files.length; i += 2)
            if (!new File(dir, files[i]).isFile())
                out.add(files[i]);
    }

    static List<String> missingBios(File games) {
        List<String> out = new ArrayList<>();
        missing(bios(games), BIOS, out);
        return out;
    }
    static List<String> missing(File games, Game g) {
        List<String> out = new ArrayList<>();
        for (int i = 0; i < g.files.length; i += 2)
            if (!path(games, g, i).isFile())
                out.add(g.files[i]);
        return out;
    }

    // Pictures and sounds: 250-c3.bin, 241-v1.v1 ...
    static boolean playsDamaged(File f) {
        if (f.getName().matches("2(56|63|68)-.*")) // Metal Slug 3, 4 and 5 check their files themselves
            return false;
        return f.getName().matches("[0-9]{3}-[cv][0-9]+\\..*");
    }
    // Beside a file kept although it is damaged (RomImport)
    static File damagedMark(File f) {
        return new File(f.getPath() + ".damaged");
    }

    static List<String> damaged(File games, Game g) {
        List<String> out = new ArrayList<>();
        for (int i = 0; i < g.files.length; i += 2)
            if (damagedMark(path(games, g, i)).exists())
                out.add(g.files[i]);
        return out;
    }
}
