// SPDX-License-Identifier: GPL-3.0-only
package local.gunrun;

import java.io.File;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;

public final class RowsTest {
    private static int failed;
    private static Rows rows;

    private static void same(String what, Object found, Object wanted) {
        if (found.equals(wanted))
            return;
        failed++;
        System.out.println("FAIL " + what + ": " + found + ", not " + wanted);
    }

    private static void write(File file, String text) throws Exception {
        file.getParentFile().mkdirs();
        Files.write(file.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static File folder() throws Exception {
        return Files.createTempDirectory("rows").toFile();
    }

    private static Choices.OfGame game(File games, String id) throws Exception {
        return new Choices.OfGame(rows.page(id), new File(games, id));
    }

    private static List<Choices.OfGame> each(File games) throws Exception {
        List<Choices.OfGame> all = new ArrayList<>();
        for (Rows.Page page : rows.pages.values())
            all.add(game(games, page.game));
        return all;
    }

    public static void main(String[] args) throws Exception {
        try (Reader from = Files.newBufferedReader(new File(args[0]).toPath())) {
            rows = new Rows(from);
        }
        list();
        one();
        presets();
        every();
        saves();
        saveFiles();
        scores();
        System.exit(failed == 0 ? 0 : 1);
    }

    private static void list() {
        same("games", String.join(" ", rows.pages.keySet()),
            "mslug mslug2 mslugx mslug3 mslug4 mslug5 mslug6 mslugxx");
        for (Rows.Page page : rows.pages.values()) {
            same(page.game + " bosses", page.bosses.size(), page.missions.size());
            for (Rows.Row row : page.rows) {
                same(row.name + "'s tab", row.tab.isEmpty() || Rows.TABS.contains(row.tab), true);
                for (String[] known : Setup.BY_NAME)
                    if (known[0].equals(row.name))
                        same(row.name + "'s names", known[1].split("\\|").length, row.choices.size());
            }
        }
        same("2 Turbo", rows.page("mslug2t").game, "mslug2");
        same("English", rows.tr("Difficulty"), "Difficulty");
        rows.inFrench = true;
        same("French", rows.tr("Difficulty"), "Difficulté");
    }

    private static void one() throws Exception {
        File games = folder();
        Choices.OfGame three = game(games, "mslug3");
        Rows.Row size = three.row("picture"), fast = three.row("fast_forward"), sound = three.row("fast_forward_sound");
        three.choose(size, 2);
        same("integer", List.of(three.get("picture"), three.get("integer_scale"), three.shown(size)), List.of(0, 1, 2));
        three.choose(size, 1);
        same("stretched", List.of(three.get("picture"), three.get("integer_scale"), three.shown(size)), List.of(1, 0, 1));
        same("nothing to hear", three.idle(sound), true);
        for (int i = fast.choices.size() - 1; i >= 0; i--) {
            three.choose(fast, i);
            same("fast forward", three.shown(fast), i);
            if (i > 0)
                same("its speed", three.row("fast_forward_speed").choices.get(three.get("fast_forward_speed")),
                    fast.choices.get(i));
        }
        three.choose(three.row("run_ahead"), 1);
        three.choose(three.row("fps60"), 1);
        same("60fps turns it off", three.get("run_ahead"), 0);
        three.choose(three.row("early_frame"), 1);
        same("and is turned off", three.get("fps60"), 0);
        three.choose(three.row("shape"), 2);
        same("4:3 has the original area", three.shown(three.row("area")), 1);
        same("which stays", three.get("area"), 0);
        same("overscan", three.idle(three.row("overscan")), false);
        // Read again, and by what starts the game
        Choices.OfGame again = game(games, "mslug3");
        for (Rows.Row row : again.rows())
            same("kept " + row.name, again.get(row.name), three.get(row.name));
        same("4:3", new Setup(new File(games, "mslug3"), "mslug3").variables(0, false).get("NEOGEOMP_WIDTH"), "320");
        String file = new String(Files.readAllBytes(new File(games, "mslug3/settings.ini").toPath()), StandardCharsets.UTF_8);
        same("the touch controls' keys", file.startsWith("[keyboard1]\nstart=1\ncoin=3\n\n[features]\ntouch_controls=1\n"), true);
    }

    private static void presets() throws Exception {
        for (Rows.Page page : rows.pages.values()) {
            Choices.OfGame one = game(folder(), page.game);
            same(page.game + " at first", one.preset(), Choices.MODERN);
            for (int preset : new int[] {Choices.WIDESCREEN, Choices.ARCADE, Choices.MODERN_60, Choices.MODERN}) {
                one.preset(preset, true);
                same(page.game + " preset", one.preset(), preset);
            }
            one.preset(Choices.ARCADE, false);
            one.preset(Choices.MODERN, false);
            same(page.game + " 16:10", one.get("shape"), 1);
            one.choose(one.row("picture"), 1);
            one.choose(one.row("shape"), 2);
            same(page.game + " own mix", one.preset(), Choices.CUSTOM);
        }
    }

    private static void every() throws Exception {
        File games = folder(), kept = new File(games, "every");
        List<Choices.OfGame> each = each(games);
        Choices.OfAll all = new Choices.OfAll(each, kept);
        Choices.OfGame one = each.get(0), five = each.get(5);
        same("no cheats for all", all.has("invincible") || all.has("rewind"), false);
        five.choose(five.row("lives"), 4);
        all.choose(all.row("lives"), 2);
        same("changed", one.get("lives"), 2);
        same("its own stays", five.get("lives"), 4);
        same("its own", all.own(five), List.of(all.row("lives")));
        all.useHere(five);
        same("as all", five.get("lives") + " " + all.own(five).size(), "2 0");
        all = new Choices.OfAll(each(games), kept);
        same("remembered", all.get("lives"), 2);
        all.put("area", 1);
        all.put("fps60", 1);
        all.put("run_ahead", 1);
        same("one of the two", all.get("fps60") + " " + all.games.get(3).get("fps60"), "0 0");
        same("not usual", all.usual(), false);
        all.reset();
        same("usual", all.usual() + " " + all.get("lives"), "true 0");
        same("the play area stays", all.games.get(2).get("area"), 1);
    }

    private static void saves() throws Exception {
        File folder = folder();
        same("none", Saves.newest(folder) == null, true);
        write(new File(folder, "mslug2-7.slot"), "a");
        write(new File(folder, "mslug2-7.slot.info"), "when=1767225600\nwhere=Mission 2\n");
        write(new File(folder, "mslug2.slot"), "a");
        write(new File(folder, "mslug2.slot.info"), "when=1767225500\n");
        Saves.Save save = Saves.newest(folder);
        same("newest", save.slot + save.where, "7Mission 2");
        write(new File(folder, "state100.bin"), "a");
        write(new File(folder, "state100.bin.info"), "when=1767225700\n");
        same("autosave", Saves.newest(folder).slot, 100);
        write(new File(folder, "state3.bin.part"), "a");
        same("no other file", Saves.newest(folder).slot, 100);
    }

    // Out of one app, into another and a PC's folder
    private static void saveFiles() throws Exception {
        File one = folder(), two = folder(), zip = new File(folder(), "saves.zip");
        same("nothing", SaveFiles.any(one), false);
        write(new File(one, "mslug3/saves/full/state1.bin"), "new");
        write(new File(one, "mslug3/saves/full/state1.bin.info"), "where=Mission 3\n");
        write(new File(one, "mslug3/saves/full/left-here"), "0");
        write(new File(one, "mslug3/files/256-p1.p1"), "a ROM");
        write(new File(one, "mslug2/saves/turbo-original-console/mslug2-7.slot"), "b");
        write(new File(one, "mslug6/saves/settings.ini"), "c");
        write(new File(one, "mslug/saves/score_attack.txt"), "d");
        write(new File(one, "mslugxx/saves/options.txt"), "e");
        String own = "mslugxx/saves/" + SaveFiles.PROGRESS + "/58410972/00000001/MetalSlugXX.sav/ML_XBLA_Options";
        write(new File(one, own), "f");
        new File(one, "mslug3/saves/full/state1.bin").setLastModified(1767225600000L);
        SaveFiles.write(one, new java.io.FileOutputStream(zip));
        write(new File(two, "mslug3/saves/full/state1.bin"), "old");
        write(new File(two, "mslug3/saves/full/state1.bin.thumb"), "old");
        same("found", java.util.Arrays.toString(SaveFiles.look(zip, two)), "[4, 1]");
        same("kept", SaveFiles.take(zip, two, false), 3);
        same("the old one", Files.readString(new File(two, "mslug3/saves/full/state1.bin").toPath()), "old");
        same("replaced", SaveFiles.take(zip, two, true), 4);
        List<Saves.Save> all = Saves.all(new File(two, "mslug3"));
        same("the new one", Files.readString(all.get(0).file.toPath()) + all.get(0).where + all.size(), "newMission 31");
        same("its time", all.get(0).file.lastModified(), 1767225600000L);
        same("not the old picture", new File(two, "mslug3/saves/full/state1.bin.thumb").exists(), false);
        same("XX's", Files.readString(new File(two, own).toPath()), "f");
        same("no ROM, no settings", new File(two, "mslug3/files").exists() || new File(two, "mslug6").exists()
            || new File(two, "mslugxx/saves/options.txt").exists(), false);
        Saves.Save turbo = Saves.all(new File(two, "mslug2")).get(0);
        same("made in", turbo.turbo + " " + turbo.full + " " + turbo.console + " " + turbo.slot, "true false true 7");
        // A PC's whole folder, and names that lead elsewhere
        try (java.util.zip.ZipOutputStream out = new java.util.zip.ZipOutputStream(new java.io.FileOutputStream(zip))) {
            for (String name : new String[] {"GunRun/user/mslug4/saves/original/state2.bin", "mslug5\\saves\\full\\state3.bin",
                     "mslug4/saves/full/../../../../x.bin", "mslugxx/saves/" + SaveFiles.PROGRESS + "/../../../x", "x.txt"}) {
                out.putNextEntry(new java.util.zip.ZipEntry(name));
                out.write('z');
            }
        }
        same("a PC's", SaveFiles.take(zip, two, false), 2);
        same("its place", new File(two, "mslug4/saves/original/state2.bin").isFile()
            && new File(two, "mslug5/saves/full/state3.bin").isFile(), true);
        // XX's own save: two missions finished
        java.nio.ByteBuffer words = java.nio.ByteBuffer.allocate(1616);
        words.put(48, (byte) 2);
        words.putInt(0, ~words.getInt(48));
        Files.write(new File(two, own).toPath(), words.array());
        same("the next mission", Saves.lastMission(new File(two, "mslugxx")), 3);
        words.put(100, (byte) 1);
        Files.write(new File(two, own).toPath(), words.array());
        same("a wrong sum", Saves.lastMission(new File(two, "mslugxx")), 0);
        byte[] dots = {'R', 'C', 'T', 'H', 'U', 'M', 'B', '1', 1, 0, 1, 0, 1, 2, (byte) 255};
        Files.write(new File(two, "a.thumb").toPath(), dots);
        same("a picture", java.util.Arrays.toString(Saves.picture(new File(two, "a"))), "[1, 1, " + 0xff0102ff + "]");
    }

    private static void scores() throws Exception {
        File table = new File(folder(), "score_attack.txt");
        same("none", Scores.best(table) == null, true);
        write(table, "arcade 5000 2026-12-25\n123400 2026-12-25 Marco area=original shape=16:9 machine=arcade rapid_fire=1\nx\n");
        same("best", Scores.best(table).points() + Scores.best(table).differs(), "123,400[0, 4]");
        write(table, "arcade 5000 2026-12-25\n");
        same("an old one", Scores.best(table).differs(), List.of(1));
    }
}
