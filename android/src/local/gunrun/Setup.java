// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: what the PC's launcher (launcher/slug/go.cpp) tells the games about their settings, so that they
// open the same menu here. The settings are in the game's folder, in settings.ini, by the same names. 3, 4 and 5 write
// it themselves; 1, 2 and X leave what was changed in choices.txt. Plain Java, for the checks on a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

final class Setup {
    // How a game ends that wants to be started again
    static final int AGAIN = 77, ATTACK = 78, TITLE = 79, SPEEDRUN = 80, BOSS_RUSH = 81;
    static final int LAST_BOSS = BOSS_RUSH + 7; // (82 on: the boss of Mission 1, 2 ... alone)
    // How the first screen says where to begin, beside those: a mission and its part (100 a mission), a save's slot
    static final int MISSION = 1000, SLOT = 2000;

    private static final String[] OPERATOR = {
        "blood", "continues", "play_time", "coins", "demo_sound", "how_to_play", "show_level", "game_language"};
    // The board's numbers for each choice; the first one is what the arcades had
    private static final int[] LEVELS = {4, 1, 2, 3, 5, 6, 7, 8}, LIVES = {3, 1, 2, 4, 5, 6, 7, 8, 9};
    private static final String[] LANGUAGES = {" -", " 0", " 2", " 3"};
    // Kept by name as well: NAME_ID, and by an older number in NAME. {name, the choices, the older numbers' order}
    static final String[][] BY_NAME = {
        {"system_mode", "mvs|aes", "mvs|aes"},
        {"run_ahead", "off|auto|1|2|3|4", "off|1|2|3|4"},
        {"hdr", "off|subtle|strong", "off|strong|subtle"},
        {"shader", "off|crt|crt-lottes|crt-royale|crt-guest|crt-light|crt-newpixie|scanlines-light|scanlines-strong"
            + "|scanlines-ossc|scanlines-dark|sharp-bilinear|bilinear|bicubic|xbrz|scalefx|your-own",
            "off|crt|crt-lottes|crt-royale|crt-guest|crt-light|scanlines-light|scanlines-strong|scanlines-ossc"
                + "|scanlines-dark|xbrz|scalefx|your-own|crt-newpixie|sharp-bilinear|bilinear|bicubic"},
        {"shader_driver", "auto|vulkan|opengl", "auto|vulkan|opengl"}};
    private static final String SECTION = "[features]";

    private final File home;
    private final String game;
    private final Map<String, Integer> values = new LinkedHashMap<>();

    Setup(File home, String game) throws IOException {
        this.home = home;
        this.game = game;
        takeChoices(home);
        if (oldEngine())
            takeVolume();
        values.putAll(read(home));
    }

    // Each setting's choice, by its place in the list
    static Map<String, Integer> read(File home) throws IOException {
        Map<String, String> all = new LinkedHashMap<>();
        for (String line : section(lines(settings(home)), SECTION)) {
            int equals = line.indexOf('=');
            if (equals > 0)
                all.put(line.substring(0, equals).trim(), line.substring(equals + 1).trim());
        }
        Map<String, Integer> found = new LinkedHashMap<>();
        for (Map.Entry<String, String> one : all.entrySet())
            if (one.getValue().matches("\\d{1,3}"))
                found.put(one.getKey(), Integer.parseInt(one.getValue()));
        for (String[] row : BY_NAME) {
            List<String> ids = List.of(row[1].split("\\|")), old = List.of(row[2].split("\\|"));
            Integer number = found.remove(row[0]);
            int at = ids.indexOf(all.getOrDefault(row[0] + "_id", ""));
            if (at < 0 && number != null)
                at = number < old.size() ? ids.indexOf(old.get(number)) : 0;
            if (at >= 0)
                found.put(row[0], at);
        }
        return found;
    }

    // What a setting's choice is in the file
    static Map<String, Object> written(String name, int choice) {
        Map<String, Object> all = new LinkedHashMap<>();
        for (String[] row : BY_NAME)
            if (row[0].equals(name)) {
                String id = row[1].split("\\|")[choice];
                int old = List.of(row[2].split("\\|")).indexOf(id);
                all.put(name + "_id", id);
                all.put(name, old < 0 ? "" : String.valueOf(old));
                return all;
            }
        all.put(name, choice);
        return all;
    }

    // (6 keeps them beside its board's memory)
    static File settings(File home) {
        return new File(home, home.getName().equals("mslug6") ? "saves/settings.ini" : "settings.ini");
    }

    // The file the player's first change goes into: what the games would have put there at their first start
    static void begin(File home, String game) throws IOException {
        if (game.equals("mslug") || game.equals("mslug2") || game.equals("mslugx"))
            takeOldSettings(home, game.equals("mslug"));
        File file = settings(home);
        file.getParentFile().mkdirs();
        if (!file.exists() && game.matches("mslug[345]")) // (as Game3Activity's)
            Files.write(file.toPath(),
                "[keyboard1]\nstart=1\ncoin=3\n\n[features]\ntouch_controls=1\n".getBytes(StandardCharsets.UTF_8));
    }

    static File choices(File home) {
        return new File(home, "choices.txt");
    }

    static File again(File home) {
        return new File(home, "again.txt");
    }

    static boolean startsAgain(int code) {
        return code >= AGAIN && code <= LAST_BOSS;
    }

    private static List<String> lines(File file) throws IOException {
        if (!file.isFile())
            return new ArrayList<>();
        return new ArrayList<>(Files.readAllLines(file.toPath(), StandardCharsets.UTF_8));
    }

    private static List<String> section(List<String> all, String section) {
        int start = all.indexOf(section);
        return start < 0 ? new ArrayList<>() : all.subList(start + 1, end(all, start));
    }

    private static int end(List<String> all, int start) {
        int end = start + 1;
        while (end < all.size() && !all.get(end).startsWith("["))
            end++;
        return end;
    }

    static String value(File home, String section, String name) throws IOException {
        for (String line : section(lines(settings(home)), section))
            if (line.matches(name + "\\s*=.*"))
                return line.substring(line.indexOf('=') + 1).trim();
        return "";
    }

    static void write(File home, Map<String, ?> changes) throws IOException {
        write(home, SECTION, changes);
    }

    // Everything else in the file stays as it was
    static void write(File home, String section, Map<String, ?> changes) throws IOException {
        List<String> all = lines(settings(home));
        if (!all.contains(section)) {
            if (!all.isEmpty())
                all.add("");
            all.add(section);
        }
        int start = all.indexOf(section);
        for (Map.Entry<String, ?> change : changes.entrySet()) {
            String line = change.getKey() + "=" + change.getValue();
            int end = end(all, start), at = start + 1;
            while (at < end && !all.get(at).replace(" ", "").startsWith(change.getKey() + "="))
                at++;
            if (at < end) {
                all.set(at, line);
                continue;
            }
            while (all.get(at - 1).isEmpty())
                at--;
            all.add(at, line);
        }
        File part = new File(settings(home).getPath() + ".part");
        Files.createDirectories(part.getParentFile().toPath());
        Files.write(part.toPath(), (String.join("\n", all) + "\n").getBytes(StandardCharsets.UTF_8));
        Files.move(part.toPath(), settings(home).toPath(), StandardCopyOption.REPLACE_EXISTING);
    }

    // What the menu of 1, 2 and X changed
    private static void takeChoices(File home) throws IOException {
        Map<String, Object> changes = new LinkedHashMap<>();
        for (String line : lines(choices(home)))
            if (line.matches("[a-z0-9_]+=\\d{1,3}") && !line.startsWith("fullscreen="))
                changes.putAll(written(line.replaceAll("=.*", ""), Integer.parseInt(line.replaceAll(".*=", ""))));
        if (!changes.isEmpty())
            write(home, changes);
        choices(home).delete();
    }

    // 1, 2 and X have the volume in player.ini: it is put there for each start, and taken back when the game changed it
    private void takeVolume() throws IOException {
        List<String> before = lines(started(home));
        int now = -1;
        for (String line : lines(new File(home, "player.ini")))
            if (line.matches("volume=\\d{1,3}"))
                now = Integer.parseInt(line.substring(7));
        if (now < 0 || before.size() > 1 && before.get(1).equals(String.valueOf(now))
            || before.isEmpty() && read(home).containsKey("volume"))
            return;
        write(home, Map.of("volume", Math.max(0, Math.min(10, 10 - now / 10))));
        if (!before.isEmpty())
            Files.write(started(home).toPath(), List.of(before.get(0), String.valueOf(now)), StandardCharsets.UTF_8);
    }

    private void giveVolume(String volume) throws IOException {
        List<String> all = lines(new File(home, "player.ini"));
        all.removeIf(line -> line.startsWith("volume="));
        all.add("volume=" + volume);
        Files.write(new File(home, "player.ini").toPath(), all, StandardCharsets.UTF_8);
    }

    // What the last start was given: the folder of its saves, and the volume
    private static File started(File home) {
        return new File(home, "started.txt");
    }

    // The settings of the short menu that 1, 2 and X had on the phone before, once: speed, view, shape, free play,
    // difficulty, lives, continue, time limit, show level. (Their volume is still in player.ini)
    static void takeOldSettings(File home, boolean showsLevel) throws IOException {
        if (settings(home).exists())
            return;
        Map<String, Integer> found = new LinkedHashMap<>();
        List<String> old = lines(new File(home, "deck.ini"));
        String[] now = old.isEmpty() ? new String[0] : old.get(0).trim().split("\\s+");
        int[] numbers = new int[9];
        boolean good = now.length == numbers.length;
        for (int i = 0; good && i < now.length; i++) {
            good = now[i].matches("\\d{1,2}");
            numbers[i] = good ? Integer.parseInt(now[i]) : 0;
        }
        if (good) {
            found.put("speed", numbers[0] == 1 ? 0 : 1);
            found.put("coins", numbers[3] == 1 ? 0 : 1);
            found.put("difficulty", place(LEVELS, numbers[4]));
            found.put("lives", place(LIVES, numbers[5]));
            found.put("continues", numbers[6] == 1 ? 0 : 1);
            found.put("play_time", Math.max(0, Math.min(3, (numbers[7] - 60) / 10)));
            if (numbers[8] == 1)
                found.put("show_level", showsLevel ? 2 : 1);
        }
        write(home, found);
    }

    private static int place(int[] list, int wanted) {
        for (int i = 0; i < list.length; i++)
            if (list[i] == wanted)
                return i;
        return 0;
    }

    private int value(String name, int choices) {
        Integer value = values.get(name);
        return value == null || value >= choices ? 0 : value;
    }

    private int operator(String name) {
        return value(name, name.equals("play_time") || name.equals("game_language") ? 4
                : name.equals("show_level")                                         ? 3
                                                                                    : 2);
    }

    boolean fast() {
        return value("speed", 2) == 0;
    }

    int language() {
        return operator("game_language");
    }

    private boolean newEngine() {
        return game.equals("mslug3") || game.equals("mslug4") || game.equals("mslug5");
    }

    private boolean oldEngine() {
        return !newEngine() && !game.equals("mslug6") && !game.equals("mslugxx");
    }

    private int width() {
        return new int[] {400, 360, 320}[value("shape", 3)];
    }

    // 0: 4:3. 1: the wide picture with the original play area. 2: the full width
    private int view() {
        return width() == 320 ? 0 : value("area", 2) == 0 ? 2 : 1;
    }

    // The home console's system ROM: the export one or Japan's (neogeo.zip). Null: the arcade's machine
    private String console() {
        for (String name : new String[] {"neo-epo.bin", "neo-po.bin"})
            if (!game.equals("mslug6") && value("system_mode", 2) == 1
                && new File(home.getAbsoluteFile().getParentFile(), "bios/" + name).isFile())
                return name;
        return null;
    }

    // The home console was chosen, but its system ROM isn't there
    boolean noConsole() {
        return !game.equals("mslug6") && value("system_mode", 2) == 1 && console() == null;
    }

    // A save fits only the play area, the version of 2 and the machine it was made with: a folder for each
    String savesName() {
        return (game.equals("mslug2t") ? "turbo-" : "") + (view() == 2 ? "full" : "original")
            + (console() == null ? "" : "-console");
    }

    // That folder, made with the saves from before there was one for each
    File saves() throws IOException {
        File all = new File(home, "saves"), folder = new File(all, savesName());
        File full = new File(all, game.equals("mslug2t") ? "turbo-full" : "full");
        if (!full.isDirectory()) {
            Files.createDirectories(full.toPath());
            File old = newEngine() ? all
                : game.equals("mslug2t") ? new File(home.getAbsoluteFile().getParentFile(), "mslug2t")
                : game.equals("mslug6")  ? new File(all, "states-full") : home;
            String kept = newEngine() ? "state\\d+\\.bin.*|eeprom\\.bin|scores\\.bin|flash.*|.*\\.sav"
                : game.equals("mslug6")  ? "slot\\d+\\.state" : ".*\\.slot(\\..*)?";
            for (File one : list(old))
                if (one.isFile() && one.getName().matches(kept))
                    one.renameTo(new File(full, game.equals("mslug6")
                            ? "mslug6-" + one.getName().replaceAll("\\D", "") + ".slot" : one.getName()));
            File scores = new File(old, "score_attack.txt"), table = new File(all, "score_attack.txt");
            if (scores.isFile() && !table.exists())
                scores.renameTo(table);
        }
        Files.createDirectories(folder.toPath());
        return folder;
    }

    // Where the saves are now, nothing made or moved
    File savesNow() {
        File all = new File(home, "saves"), full = new File(all, game.equals("mslug2t") ? "turbo-full" : "full");
        File before = game.equals("mslug2t") ? new File(home.getAbsoluteFile().getParentFile(), "mslug2t") : home;
        return full.isDirectory() ? new File(all, savesName()) : newEngine() ? all : before;
    }

    private static File[] list(File folder) {
        File[] all = folder.listFiles();
        return all == null ? new File[0] : all;
    }

    // SLUG_START: a way to play, a boss alone or a mission
    private static String startWord(int start) {
        return start == ATTACK ? "attack"
            : start == SPEEDRUN ? "speedrun"
            : start == BOSS_RUSH ? "bossrush"
            : start > BOSS_RUSH && start <= LAST_BOSS ? "bossrush" + (start - BOSS_RUSH)
            : start >= MISSION && start < SLOT ? String.valueOf((start - MISSION) / 100) : "";
    }

    // start: how the last game ended, a place from the first screen (MISSION, SLOT) or 0. An empty value takes the
    // variable away
    Map<String, String> variables(int start, boolean load) throws IOException {
        Map<String, String> all = new LinkedHashMap<>();
        boolean attack = start == ATTACK;
        String save = start >= SLOT ? String.valueOf(start - SLOT) : load ? "0" : "";
        String begins = startWord(start), from = start >= MISSION && start < SLOT ? String.valueOf(start % 100) : "";
        String volume = String.valueOf(100 - 10 * value("volume", 11));
        String shape = " shape=" + (width() == 400 ? "16:9" : width() == 360 ? "16:10" : "4:3");
        String area = "area=" + (view() == 2 ? "full" : "original") + shape;
        // (3, 4 and 5 are told the folder by Game3Activity)
        File saves = newEngine() ? null : saves(), table = new File(home, "saves/score_attack.txt");
        Files.write(started(home).toPath(), List.of(savesName(), volume), StandardCharsets.UTF_8);
        if (game.equals("mslug6")) {
            all.put("SLUG_PHONE", "1");
            all.put("SLUG_RESTART", "1");
            all.put("SLUG_SAVES", saves.getPath());
            all.put("SLUG_ATTACK_TABLE", table.getPath());
            all.put("SLUG_ATTACK_KIND", area);
            all.put("SLUG_LOAD", save);
            all.put("SLUG_TITLE", value("boot", 2) == 0 ? "1" : "");
            all.put("SLUG_START", begins);
            all.put("SLUG_FROM", from);
            return all;
        }
        int level = value("difficulty", LEVELS.length), lives = value("lives", LIVES.length);
        int time = operator("play_time");
        all.put("SLUG_PHONE", "1");
        all.put("SLUG_LOAD", save);
        all.put("SLUG_START", begins);
        all.put("SLUG_FROM", from);
        all.put("SLUG_ATTACK_TABLE", table.getPath());
        all.put("SLUG_ATTACK_KIND",
            area + (console() == null ? " machine=arcade" : " machine=console") + (game.equals("mslug2") ? " version=original" : game.equals("mslug2t") ? " version=turbo" : ""));
        boolean usual = level == 0 && lives == 0 && time == 0;
        all.put("SLUG_ATTACK_BOARD", usual ? "" : attack ? "run" : "other");
        all.put("SLUG_RUN_LEVEL", String.valueOf(LEVELS[level]));
        all.put("SLUG_RUN_LIVES", String.valueOf(LIVES[lives]));
        all.put("MSLUG_DIPS",
            (operator("coins") == 0 ? "1 " : "0 ") + LEVELS[attack ? 0 : level] + " " + LIVES[attack ? 0 : lives]
                + (operator("continues") == 0 ? " 1 " : " 0 ") + (60 + 10 * (attack ? 0 : time))
                + (operator("show_level") == (game.equals("mslug") ? 2 : 1) ? " 1" : " 0"));
        all.put("SLUG_DIPS_MORE",
            (operator("demo_sound") == 0 ? "-" : "0") + (operator("how_to_play") == 0 ? " -" : " 0")
                + (operator("blood") == 0 ? " 1" : " 0") + LANGUAGES[language()]);
        all.put("SLUG_LANGUAGES", game.equals("mslug5") ? "2" : "");
        all.put("SLUG_VOLUME", volume);
        all.put("SLUG_STRETCH", value("picture", 2) == 1 ? "1" : "");
        all.put("SLUG_AES", console() == null ? "" : console());
        StringBuilder now = new StringBuilder(value("shape", 3) + " " + value("area", 2) + " " + value("speed", 2) + " "
            + value("picture", 2) + " " + level + " " + lives + (console() == null ? " 0" : " 1"));
        for (String name : OPERATOR)
            now.append(' ').append(operator(name));
        all.put("SLUG_NOW", now.toString());
        all.put("SLUG_CHOICES", choices(home).getPath());
        if (newEngine()) {
            all.put("NEOGEOMP_WIDTH", String.valueOf(width()));
            all.put("NEOGEOMP_EXTENDED", view() == 0 ? "0" : "1");
            all.put("NEOGEOMP_REACH", view() == 1 ? "0" : "");
        } else {
            all.put("SLUG_HOME", saves.getPath());
            giveVolume(volume);
            all.put("SLUG_PADS", pads());
            all.put("SLUG_SETUP", (fast() ? "1 " : "0 ") + view() + (width() == 400 ? " 1 1" : " 0 1"));
            all.put("SLUG_BOOT", value("boot", 2) == 0 ? titleAt() : "");
        }
        return all;
    }

    // A gamepad's buttons, as the menu's Set up buttons wrote them: ten for each player
    private String pads() throws IOException {
        String[] names = {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "start", "coin"};
        String[] usual = {"dpup", "dpdown", "dpleft", "dpright", "x", "a", "b", "y", "start", "none"};
        List<String> all = lines(settings(home));
        StringBuilder pads = new StringBuilder();
        for (int player = 1; player <= 2; player++)
            for (int i = 0; i < names.length; i++) {
                String pad = usual[i];
                int start = all.indexOf("[gamepad" + player + "]");
                for (String line : start < 0 ? new ArrayList<String>() : all.subList(start + 1, end(all, start)))
                    if (line.matches(names[i] + "\\s*=\\s*\\S+\\s*"))
                        pad = line.substring(line.indexOf('=') + 1).trim();
                pads.append(pad).append(' ');
            }
        return pads.toString();
    }

    // The frames to skip, up to the last empty picture before the title
    private String titleAt() {
        if (console() != null)
            return game.equals("mslug") ? (fast() ? "977" : "999")
                : game.equals("mslugx") ? (fast() ? "779" : "867") : fast() ? "691" : "812";
        if (game.equals("mslug"))
            return language() == 1 ? (fast() ? "1512" : "1620") : fast() ? "1212" : "1320";
        if (game.equals("mslugx"))
            return fast() ? "176" : "260";
        return fast() ? "816" : "958";
    }

    // The game ended with this code: what the first screen reads to start it again, or nothing.
    // "77 0" goes on where the player was: not in another language, which the saved game's texts would not have
    static void leaveAgain(File home, String game, int code, int languageBefore) throws IOException {
        if (!startsAgain(code))
            return;
        Setup next = new Setup(home, game);
        List<String> before = lines(started(home));
        String was = before.isEmpty() ? next.savesName() : before.get(0);
        // The place kept in the folder of another play area or machine waits there, with a mark
        boolean load = was.equals(next.savesName());
        if (!load) {
            File left = new File(home, "saves/" + was + "/left-here");
            Files.createDirectories(left.getParentFile().toPath());
            Files.write(left.toPath(), "0".getBytes(StandardCharsets.UTF_8));
            load = new File(home, "saves/" + next.savesName() + "/left-here").delete();
        }
        load &= code == AGAIN && next.language() == languageBefore;
        Files.write(again(home).toPath(), (code + (load ? " 0" : "")).getBytes(StandardCharsets.UTF_8));
    }

    // Android took the app away (true), or the player came back to it (false)
    static void away(File home, boolean away) {
        File mark = new File(home, "away");
        try {
            if (away)
                Files.write(mark.toPath(), new byte[] {'1'});
            else
                mark.delete();
        } catch (IOException e) {
            mark.delete();
        }
    }

    // The autosave made as the app was taken away, when the player has not come back since: else null
    File left() throws IOException {
        long when = new File(home, "away").lastModified();
        File[] files = saves().listFiles();
        for (File file : files == null || when == 0 ? new File[0] : files)
            if (file.getName().matches("state100\\.bin|.*-100\\.slot")
                && Math.abs(file.lastModified() - when) < 15000)
                return file;
        return null;
    }

    // {the code or 0, 1 to load the place the player was at}, once
    static int[] takeAgain(File home) {
        int[] found = {0, 0};
        try {
            List<String> all = lines(again(home));
            if (!all.isEmpty() && all.get(0).matches("\\d\\d( 0)?")) {
                found[0] = Integer.parseInt(all.get(0).substring(0, 2));
                found[1] = all.get(0).length() > 2 ? 1 : 0;
            }
        } catch (IOException e) {
            return found;
        }
        again(home).delete();
        return found;
    }
}
