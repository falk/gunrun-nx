// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the rows of the PC launcher's settings for each game, its missions and its bosses, as
// assets/rows.txt has them (tools/android_rows.py makes it from the PC's own lists). Plain Java, for the checks on a PC.
package local.gunrun;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.Reader;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

final class Rows {
    static final class Row {
        final String name, tab, title, words, joined, idle;
        final boolean more, own; // (more: under Advanced; own: not a setting for all games)
        final List<String> choices;
        Row(String[] part) {
            name = part[1];
            tab = part[2]; // ("": shown by the row it is joined with)
            more = part[3].equals("1");
            own = part[4].equals("1");
            title = part[5];
            words = part[6];
            choices = part[7].isEmpty() ? List.of("Off", "On") : List.of(part[7].split("\\|"));
            joined = part[10];
            idle = part[11];
        }
    }

    static final class Mission {
        final String where;
        final List<String> parts; // The places after its beginning
        Mission(String where, String parts) {
            this.where = where;
            this.parts = parts.isEmpty() ? List.of() : List.of(parts.split("\\|", -1));
        }
    }

    static final class Page {
        final String game;
        final List<Row> rows = new ArrayList<>();
        final List<Mission> missions = new ArrayList<>();
        int boss; // Its number as a part of a mission. 0: none can be started at
        List<String> bosses = List.of(); // Each mission's
        Page(String game) {
            this.game = game;
        }
        Row row(String name) {
            for (Row row : rows)
                if (row.name.equals(name))
                    return row;
            return null;
        }
    }

    static final List<String> TABS = List.of("Game", "Display", "Audio", "Controls", "System", "Training", "Cheats");
    final Map<String, Page> pages = new LinkedHashMap<>();
    private final Map<String, String> french = new LinkedHashMap<>();
    boolean inFrench;

    Rows(Reader from) throws IOException {
        Page page = null;
        BufferedReader lines = new BufferedReader(from);
        for (String line; (line = lines.readLine()) != null;) {
            String[] part = line.split("\t", -1);
            switch (part[0]) {
                case "game":
                    pages.put(part[1], page = new Page(part[1]));
                    break;
                case "row":
                    page.rows.add(new Row(part));
                    break;
                case "mission":
                    page.missions.add(new Mission(part[1], part[2]));
                    break;
                case "boss":
                    page.boss = Integer.parseInt(part[1]);
                    break;
                case "bosses":
                    page.bosses = List.of(part[1].split("\\|"));
                    break;
                case "fr":
                    french.put(part[1], part[2]);
                    break;
                default:
                    throw new IOException("rows.txt: " + line);
            }
        }
    }

    // 2 Turbo has the page of 2
    Page page(String game) {
        return pages.get(game.equals("mslug2t") ? "mslug2" : game);
    }

    String tr(String text) {
        return inFrench ? french.getOrDefault(text, text) : text;
    }
}
