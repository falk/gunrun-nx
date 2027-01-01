// The Android app's import of the player's sets (Games.java, RomImport.java) on a PC: run_games_test.py.
// GamesTest list: every game and file with its checksum. GamesTest import FOLDER ZIP...: the zips imported, then what
// is there and what is missing.
package local.gunrun;

import java.io.File;
import java.io.FileInputStream;

public class GamesTest {
    static void list(String id, String[] f) {
        for (int i = 0; i < f.length; i += 2)
            System.out.println(id + " " + f[i] + " " + f[i + 1]);
    }

    public static void main(String[] a) throws Exception {
        if (a[0].equals("list")) {
            list("neogeo", Games.BIOS);
            for (Games.Game g : Games.ALL)
                list(g.id, g.files);
            return;
        }
        File games = new File(a[1]);
        RomImport r = new RomImport();
        for (int i = 2; i < a.length; i++)
            try (FileInputStream in = new FileInputStream(a[i])) {
                r.zip(new File(a[i]).getName(), in, games);
            }
        System.out.println(
            "kept " + r.kept + " unknown " + r.unknown + " damaged " + r.damaged + " notzip " + r.notZip);
        for (RomImport.Zip zip : r.zips) {
            RomCheck c = RomCheck.of(games, zip);
            System.out.println("said " + c.file + " " + c.kind + " " + (c.game == null ? "-" : c.game.id) + " " + c.part + "+" + c.more);
        }
        System.out.println("missing neogeo " + Games.missingBios(games).size());
        for (Games.Game g : Games.ALL)
            System.out.println(
                "missing " + g.id + " " + Games.missing(games, g).size() + " damaged " + Games.damaged(games, g));
    }
}
