// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: why a file the player added can't be used, as the PC's launcher says it (launcher/slug/romcheck.h
// and Explain in description.cpp). Asked once all the files are in (RomImport), so that a set may come in parts. Plain
// Java: tests/test_android_games runs it on a PC.
package local.gunrun;

import java.io.File;
import java.util.List;
import java.util.Locale;
import java.util.Map;

final class RomCheck {
    enum Kind {
        READY, // the game can be played
        BOARD, // neogeo.zip or awbios.zip, complete
        NOT_OPEN, OTHER_ARCHIVE, NONE, MISSING, OTHER_VERSION, DAMAGED,
        HURT, // pictures or sounds are damaged: it plays all the same
        TURBO_ALONE, NEEDS_NEOGEO, NEEDS_AWBIOS
    }

    final Kind kind;
    final String file;
    final Games.Game game; // (null: neogeo.zip, or no game known)
    final String part; // the first file that is not as it should be
    final int more; // how many others

    private RomCheck(Kind kind, String file, Games.Game game, String part, int more) {
        this.kind = kind;
        this.file = file;
        this.game = game;
        this.part = part;
        this.more = more;
    }

    private static String last(String path) {
        return path.substring(Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')) + 1);
    }

    // "roms/MSLUG3 (1).zip": mslug3
    private static String stem(String path) {
        String name = last(path);
        int dot = name.lastIndexOf('.');
        return (dot < 0 ? name : name.substring(0, dot)).replaceAll("\\s*\\(\\d+\\)$", "").toLowerCase(Locale.ROOT);
    }

    private static int matches(RomImport.Zip zip, String[] files) {
        int count = 0;
        for (int i = 0; i < files.length; i += 2)
            if (!files[i + 1].equals("-") && zip.files.containsValue(Long.parseLong(files[i + 1], 16)))
                count++;
        return count;
    }

    static RomCheck of(File games, RomImport.Zip zip) {
        String name = stem(zip.name);
        if (!zip.opens)
            return new RomCheck(
                zip.name.toLowerCase(Locale.ROOT).endsWith(".rar") ? Kind.OTHER_ARCHIVE : Kind.NOT_OPEN,
                zip.name, null, "", 0);
        Games.Game game = Games.byId(name);
        if (game == null && !name.equals("neogeo")) {
            int most = 0;
            for (Games.Game one : Games.ALL)
                if (matches(zip, one.files) > most) {
                    most = matches(zip, one.files);
                    game = one;
                }
        }
        if (game == null && (name.equals("neogeo") || matches(zip, Games.BIOS) > 0)) {
            List<String> missing = Games.missingBios(games);
            return missing.isEmpty() ? new RomCheck(Kind.BOARD, zip.name, null, "", 0)
                                     : bad(zip, null, missing, Games.BIOS);
        }
        int matched = game == null ? 0 : matches(zip, game.files);
        if (matched == 0)
            return new RomCheck(Kind.NONE, zip.name, game, "", 0);
        List<String> missing = Games.missing(games, game);
        boolean six = game.id.equals("mslug6"), board = zip.files.containsValue(0x719b2b0bL);
        if (six && board && matched == 1 && !missing.contains("bios0.ic23")) // (awbios.zip)
            return new RomCheck(missing.isEmpty() ? Kind.READY : Kind.BOARD, zip.name, game, "", 0);
        if (six && !board && missing.equals(List.of("bios0.ic23")))
            return new RomCheck(Kind.NEEDS_AWBIOS, zip.name, game, "", 0);
        Games.Game two = Games.byId("mslug2");
        if (game.id.equals("mslug2t") && !missing.isEmpty() && Games.missing(games, two).size() == two.files.length / 2
            && zip.files.containsValue(0xdf5d6fbcL)) // (Turbo's own program)
            return new RomCheck(Kind.TURBO_ALONE, zip.name, game, "", 0);
        if (!missing.isEmpty())
            return bad(zip, game, missing, game.files);
        List<String> hurt = Games.damaged(games, game);
        if (zip.damaged && !hurt.isEmpty())
            return new RomCheck(Kind.HURT, zip.name, game, String.join(", ", hurt), 0);
        if (Games.neoGeo(game) && !Games.missingBios(games).isEmpty())
            return new RomCheck(Kind.NEEDS_NEOGEO, zip.name, game, "", 0);
        return new RomCheck(Kind.READY, zip.name, game, "", 0);
    }

    private static RomCheck bad(RomImport.Zip zip, Games.Game game, List<String> missing, String[] files) {
        String first = missing.get(0);
        long wanted = 0;
        for (int i = 0; i < files.length; i += 2)
            if (files[i].equals(first))
                wanted = Long.parseLong(files[i + 1], 16);
        int more = missing.size() - 1;
        if (zip.files.containsValue(wanted)) // (the zip says it has it, but something else came out)
            return new RomCheck(Kind.DAMAGED, zip.name, game, first, more);
        for (Map.Entry<String, Long> one : zip.files.entrySet())
            if (stem(one.getKey()).equals(stem(first)))
                return new RomCheck(Kind.OTHER_VERSION, zip.name, game, last(one.getKey()), more);
        return new RomCheck(Kind.MISSING, zip.name, game, first, more);
    }
}
