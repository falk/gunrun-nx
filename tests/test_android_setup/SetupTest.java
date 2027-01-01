// SPDX-License-Identifier: GPL-3.0-only
package local.gunrun;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;
import java.util.Map;

public final class SetupTest {
    private static int failed;

    private static void same(String what, Object found, Object wanted) {
        if (found.equals(wanted))
            return;
        failed++;
        System.out.println("FAIL " + what + ": " + found + ", not " + wanted);
    }

    private static void write(File file, String text) throws Exception {
        Files.write(file.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static String read(File file) throws Exception {
        return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8);
    }

    private static File folder() throws Exception {
        return Files.createTempDirectory("setup").toFile();
    }

    public static void main(String[] args) throws Exception {
        first();
        changed();
        old();
        startedAgain();
        byName();
        savesOfTheirOwn();
        volume();
        away();
        System.exit(failed == 0 ? 0 : 1);
    }

    // As the PC's launcher starts them, with nothing chosen
    private static void first() throws Exception {
        Map<String, String> one = new Setup(folder(), "mslug").variables(0, false);
        same("dips", one.get("MSLUG_DIPS"), "1 4 3 1 60 0");
        same("more dips", one.get("SLUG_DIPS_MORE"), "- - 1 -");
        same("now", one.get("SLUG_NOW"), "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0");
        same("setup", one.get("SLUG_SETUP"), "1 2 1 1");
        same("title", one.get("SLUG_BOOT"), "1212");
        same("no save", one.get("SLUG_LOAD"), "");
        same("volume", one.get("SLUG_VOLUME"), "100");
        Map<String, String> four = new Setup(folder(), "mslug4").variables(0, false);
        same("width", four.get("NEOGEOMP_WIDTH"), "400");
        same("no setup", four.containsKey("SLUG_SETUP"), false);
    }

    private static void changed() throws Exception {
        File home = folder();
        write(Setup.settings(home), "[keyboard1]\nstart=1\n\n[features]\ntouch_controls=1\nlives=2\n\n[other]\nlives=7\n");
        write(Setup.choices(home), "speed=1\ndifficulty=7\nlives=4\ncoins=1\nshow_level=1\ngame_language=1\n"
            + "volume=3\nfullscreen=1\nshape=-1\n");
        Setup setup = new Setup(home, "mslugx");
        same("file", read(Setup.settings(home)),
            "[keyboard1]\nstart=1\n\n[features]\ntouch_controls=1\nlives=4\nspeed=1\ndifficulty=7\ncoins=1\n"
                + "show_level=1\ngame_language=1\nvolume=3\n\n[other]\nlives=7\n");
        same("taken once", Setup.choices(home).exists(), false);
        Map<String, String> all = setup.variables(0, false);
        same("dips", all.get("MSLUG_DIPS"), "0 8 5 1 60 1");
        same("more dips", all.get("SLUG_DIPS_MORE"), "- - 1 0");
        same("now", all.get("SLUG_NOW"), "0 0 1 0 7 4 0 0 0 0 1 0 0 1 1");
        same("title", all.get("SLUG_BOOT"), "260");
        same("volume", all.get("SLUG_VOLUME"), "70");
        same("scores", all.get("SLUG_ATTACK_BOARD"), "other");
        same("attack", setup.variables(Setup.ATTACK, false).get("MSLUG_DIPS"), "0 4 3 1 60 1");
        write(Setup.settings(home), "[features]\nlives=99\nspeed=x\nshow_level=\n");
        same("not a choice", new Setup(home, "mslugx").variables(0, false).get("MSLUG_DIPS"), "1 4 3 1 60 0");
    }

    // The settings of 0.23
    private static void old() throws Exception {
        File home = folder();
        write(new File(home, "deck.ini"), "0 2 1 1 6 5 0 80 1\n");
        Setup.takeOldSettings(home, true);
        Map<String, String> all = new Setup(home, "mslug").variables(0, false);
        same("dips", all.get("MSLUG_DIPS"), "1 6 5 0 80 1");
        same("setup", all.get("SLUG_SETUP"), "0 2 1 1");
        write(new File(home, "deck.ini"), "1 2 1 1 1 1 1 60 0\n");
        Setup.takeOldSettings(home, true);
        same("once", new Setup(home, "mslug").variables(0, false).get("MSLUG_DIPS"), "1 6 5 0 80 1");
    }

    private static void startedAgain() throws Exception {
        File home = folder();
        Setup.leaveAgain(home, "mslug", 0, 0);
        same("ended", Setup.takeAgain(home)[0], 0);
        Setup.leaveAgain(home, "mslug", Setup.AGAIN, 0);
        int[] again = Setup.takeAgain(home);
        same("again", List.of(again[0], again[1]), List.of(77, 1));
        same("once", Setup.takeAgain(home)[0], 0);
        Setup.leaveAgain(home, "mslug", Setup.SPEEDRUN, 0);
        again = Setup.takeAgain(home);
        same("speedrun", List.of(again[0], again[1]), List.of(80, 0));
        write(Setup.choices(home), "game_language=1\n");
        Setup.leaveAgain(home, "mslug", Setup.AGAIN, 0);
        again = Setup.takeAgain(home);
        same("another language", List.of(again[0], again[1]), List.of(77, 0));
    }

    // The settings kept by name, as the PC has them
    private static void byName() throws Exception {
        File home = folder();
        write(Setup.settings(home), "[features]\nrun_ahead=2\nhdr=1\n");
        write(Setup.choices(home), "system_mode=1\n");
        same("older numbers", Setup.read(home), Map.of("run_ahead", 3, "hdr", 2));
        new Setup(home, "mslug");
        same("both ways", read(Setup.settings(home)),
            "[features]\nrun_ahead=2\nhdr=1\nsystem_mode_id=aes\nsystem_mode=1\n");
        same("no older number", Setup.written("run_ahead", 1), Map.of("run_ahead_id", "auto", "run_ahead", ""));
        same("no system ROM", new Setup(home, "mslug").noConsole(), true);
    }

    private static void savesOfTheirOwn() throws Exception {
        File games = folder(), home = new File(games, "mslug2"), turbo = new File(games, "mslug2t");
        home.mkdirs();
        turbo.mkdirs();
        write(new File(home, "mslug2-3.slot"), "a");
        write(new File(home, "mslug2-3.slot.info"), "when=1\n");
        write(new File(home, "score_attack.txt"), "1000\n");
        write(new File(turbo, "mslug2.slot"), "b");
        Setup one = new Setup(home, "mslug2");
        one.variables(0, false);
        same("moved", read(new File(home, "saves/full/mslug2-3.slot")) + new File(one.saves(), "mslug2-3.slot.info").isFile(),
            "atrue");
        same("scores", new File(home, "saves/score_attack.txt").isFile(), true);
        same("turbo's", read(new File(new Setup(home, "mslug2t").saves(), "mslug2.slot")), "b");
        // Another play area has saves of its own; going back finds the place again
        write(Setup.choices(home), "area=1\n");
        Setup.leaveAgain(home, "mslug2", Setup.AGAIN, 0);
        same("other area", Setup.takeAgain(home)[1], 0);
        same("its folder", new Setup(home, "mslug2").variables(0, false).get("SLUG_HOME").endsWith("original"), true);
        write(Setup.choices(home), "area=0\n");
        Setup.leaveAgain(home, "mslug2", Setup.AGAIN, 0);
        same("back again", Setup.takeAgain(home)[1], 1);
    }

    // Taken away by Android in the middle of a game
    private static void away() throws Exception {
        File home = folder();
        Setup now = new Setup(home, "mslug");
        File save = new File(now.saves(), "mslug-100.slot");
        write(save, "");
        same("never away", now.left() == null, true);
        Setup.away(home, true);
        same("away", now.left(), save);
        save.setLastModified(System.currentTimeMillis() - 60000);
        same("an older autosave", now.left() == null, true);
        write(save, "");
        Setup.away(home, false);
        same("back", now.left() == null, true);
    }

    private static void volume() throws Exception {
        File home = folder(), player = new File(home, "player.ini");
        write(player, "p1_a=G\nvolume=70\n");
        same("from before", new Setup(home, "mslugx").variables(0, false).get("SLUG_VOLUME"), "70");
        write(player, "p1_a=G\nvolume=40\n");
        new Setup(home, "mslugx");
        same("changed in the game", Setup.read(home).get("volume"), 6);
        Setup.write(home, Map.of("volume", 1));
        new Setup(home, "mslugx").variables(0, false);
        same("changed on the first screen", read(player).replace("\r", ""), "p1_a=G\nvolume=90\n");
    }
}
