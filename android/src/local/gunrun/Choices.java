// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the settings as the first screen shows and changes them, for one game or for all of them, by the
// PC launcher's rules (launcher/recomp-common/launcher/src/app.cpp, shared/slug_either.h). Plain Java, for the checks on
// a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

abstract class Choices {
    // The presets, in the order they are shown
    static final int MODERN = 0, MODERN_60 = 1, WIDESCREEN = 2, ARCADE = 3, CUSTOM = 4;
    private static final List<String> LAG = List.of("run_ahead", "early_frame", "one_frame_less", "late_reading");

    abstract List<Rows.Row> rows();
    abstract int get(String name);
    abstract void put(String name, int value) throws IOException;

    Rows.Row row(String name) {
        for (Rows.Row row : rows())
            if (row.name.equals(name))
                return row;
        return null;
    }

    boolean has(String name) {
        return row(name) != null;
    }

    // Turning one on turns the other off: 60fps and the input lag options; Stretch to fill and Integer scale
    static boolean either(String a, String b) {
        return a.equals("picture") && b.equals("integer_scale") || b.equals("picture") && a.equals("integer_scale")
            || a.equals("fps60") && LAG.contains(b) || b.equals("fps60") && LAG.contains(a);
    }

    private static List<Integer> speeds(Rows.Row row) {
        List<Integer> all = new ArrayList<>();
        for (String one : row.joined.substring(row.joined.indexOf(':') + 1).split(","))
            all.add(Integer.parseInt(one));
        return all;
    }

    // The choice a row shows: two settings may share one row
    int shown(Rows.Row row) {
        int value = get(row.name);
        if (row.name.equals("area") && has("shape") && get("shape") == 2)
            return 1; // (4:3 has only the original play area. The choice stays for later)
        if (row.joined.equals("integer_scale"))
            return get("integer_scale") == 1 ? 2 : value;
        if (row.joined.startsWith("fast_forward_speed"))
            return value == 0 ? 0 : 1 + speeds(row).indexOf(get("fast_forward_speed"));
        return value;
    }

    void choose(Rows.Row row, int choice) throws IOException {
        if (row.joined.equals("integer_scale")) {
            put("integer_scale", choice == 2 ? 1 : 0);
            put("picture", choice == 1 ? 1 : 0);
        } else if (row.joined.startsWith("fast_forward_speed")) {
            if (choice > 0)
                put("fast_forward_speed", speeds(row).get(choice - 1));
            put("fast_forward", choice > 0 ? 1 : 0);
        } else {
            put(row.name, choice);
        }
    }

    boolean locked(Rows.Row row) {
        return row.name.equals("area") && has("shape") && get("shape") == 2;
    }

    // Does nothing as the others are now, and is left out
    boolean idle(Rows.Row row) {
        if (row.idle.isEmpty())
            return false;
        for (String one : row.idle.split(";")) {
            String name = one.substring(0, one.indexOf('='));
            if (!List.of(one.substring(one.indexOf('=') + 1).split(",")).contains(String.valueOf(get(name))))
                return false;
        }
        return true;
    }

    boolean hasPresets() {
        return has("shape") && has("area") && has("picture");
    }

    int preset() {
        int shape = get("shape"), area = get("area"), speed = has("speed") ? get("speed") : shape == 2 ? 1 : 0;
        if (has("fps60") && get("fps60") == 1)
            return shape != 2 && area == 0 && speed == 0 ? MODERN_60 : CUSTOM;
        if (speed == 0 && shape != 2)
            return area == 0 ? MODERN : WIDESCREEN;
        return speed == 1 && shape == 2 && get("picture") == 0 ? ARCADE : CUSTOM;
    }

    // wide: the screen is nearer to 16:9 than to 16:10
    void preset(int to, boolean wide) throws IOException {
        if (has("fps60"))
            put("fps60", to == MODERN_60 ? 1 : 0);
        put("shape", to == ARCADE ? 2 : get("shape") != 2 ? get("shape") : wide ? 0 : 1);
        if (to != ARCADE)
            put("area", to == WIDESCREEN ? 1 : 0);
        if (has("speed"))
            put("speed", to == ARCADE ? 1 : 0);
        put("picture", 0);
    }

    static final class OfGame extends Choices {
        final String game;
        private final File home;
        private final Rows.Page page;
        private final Map<String, Integer> values;

        OfGame(Rows.Page page, File home) throws IOException {
            this.page = page;
            this.home = home;
            game = page.game;
            Setup.begin(home, game);
            new Setup(home, game); // (takes what the game's own menu changed)
            values = Setup.read(home);
        }

        @Override
        List<Rows.Row> rows() {
            return page.rows;
        }

        @Override
        int get(String name) {
            Rows.Row row = row(name);
            int value = values.getOrDefault(name, 0);
            return row != null && value >= row.choices.size() && !name.equals("fast_forward") ? 0 : value;
        }

        // Another setting that excludes this one is on
        boolean taken(String name) {
            for (Rows.Row row : page.rows)
                if (either(name, row.name) && get(row.name) != 0)
                    return true;
            return false;
        }

        @Override
        void put(String name, int value) throws IOException {
            Map<String, Object> all = new LinkedHashMap<>();
            for (Rows.Row row : page.rows)
                if (value != 0 && either(name, row.name) && get(row.name) != 0) {
                    all.putAll(Setup.written(row.name, 0));
                    values.put(row.name, 0);
                }
            all.putAll(Setup.written(name, value));
            values.put(name, value);
            Setup.write(home, all);
        }
    }

    // For every game: a game with another value of its own keeps it
    static final class OfAll extends Choices {
        final List<OfGame> games;
        private final List<Rows.Row> rows = new ArrayList<>();
        private final File home;
        private final Map<String, Integer> kept;

        // home: the folder that remembers them
        OfAll(List<OfGame> games, File home) throws IOException {
            this.games = games;
            this.home = home;
            kept = Setup.read(home);
            for (OfGame game : games)
                for (Rows.Row row : game.rows())
                    if (!row.own && !known(row) && (with(row).size() > 1 || row.tab.equals("Controls")))
                        rows.add(row);
        }

        private boolean known(Rows.Row row) {
            for (Rows.Row one : rows)
                if (same(one, row))
                    return true;
            return false;
        }

        private static boolean same(Rows.Row a, Rows.Row b) {
            return b != null && a.name.equals(b.name) && a.choices.equals(b.choices);
        }

        List<OfGame> with(Rows.Row row) {
            List<OfGame> all = new ArrayList<>();
            for (OfGame game : games)
                if (same(row, game.row(row.name)))
                    all.add(game);
            return all;
        }

        @Override
        List<Rows.Row> rows() {
            return rows;
        }

        // What was chosen here, or else what most games have
        @Override
        int get(String name) {
            Rows.Row row = row(name);
            if (kept.containsKey(name) || row == null)
                return kept.getOrDefault(name, 0);
            Map<Integer, Integer> count = new LinkedHashMap<>();
            int best = 0, most = 0;
            for (OfGame game : with(row)) {
                int value = game.get(name), now = count.merge(value, 1, Integer::sum);
                if (now > most) {
                    most = now;
                    best = value;
                }
            }
            return best;
        }

        @Override
        void put(String name, int value) throws IOException {
            put(name, value, false);
        }

        private void put(String name, int value, boolean everyone) throws IOException {
            Rows.Row row = row(name);
            int before = get(name);
            for (Rows.Row other : rows)
                if (value != 0 && either(name, other.name) && get(other.name) != 0)
                    put(other.name, 0, everyone);
            for (OfGame game : with(row))
                if (everyone || !(value != 0 && game.taken(name)) && game.get(name) == before)
                    game.put(name, value);
            kept.put(name, value);
            Setup.write(home, Setup.written(name, value));
        }

        boolean differs(Rows.Row row, OfGame game) {
            return game.shown(game.row(row.name)) != shown(row);
        }

        // A game's rows that are not as they are here
        List<Rows.Row> own(OfGame game) {
            List<Rows.Row> all = new ArrayList<>();
            for (Rows.Row row : rows)
                if (!row.tab.isEmpty() && with(row).contains(game) && !game.idle(game.row(row.name)) && differs(row, game))
                    all.add(row);
            return all;
        }

        void useHere(OfGame game) throws IOException {
            for (Rows.Row row : own(game)) {
                game.choose(game.row(row.name), shown(row));
                if (row.name.equals("area"))
                    game.put("area", get("area"));
            }
        }

        boolean usual() {
            for (OfGame game : games)
                for (Rows.Row row : rows)
                    if (!row.name.equals("area") && with(row).contains(game) && game.get(row.name) != 0)
                        return false;
            return true;
        }

        // The play area stays
        void reset() throws IOException {
            for (Rows.Row row : rows)
                if (!row.name.equals("area"))
                    put(row.name, 0, true);
        }
    }
}
