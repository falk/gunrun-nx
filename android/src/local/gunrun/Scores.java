// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: Score attack's table as the games write it (shared/training/slug_attack_table.h). Plain Java, for
// the checks on a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class Scores {
    static final class Score {
        final int number;
        private final List<String> with = new ArrayList<>(); // name=value

        Score(int number) {
            this.number = number;
        }

        String points() {
            return String.format(Locale.ROOT, "%,d", number);
        }

        // The places in Original play area, Arcade speed, Home console, Not Turbo, Rapid fire, Vulcan Fix
        List<Integer> differs() {
            String[] usual = {"area=original", "speed=arcade", "machine=console", "version=original", "rapid_fire=1",
                "vulcan_fix=1"};
            List<Integer> all = new ArrayList<>();
            for (int i = 0; i < usual.length; i++)
                if (with.contains(usual[i]))
                    all.add(i);
            return all;
        }
    }

    // Null: none yet
    static Score best(File table) {
        Score best = null;
        try {
            if (table.isFile())
                for (String line : Files.readAllLines(table.toPath(), StandardCharsets.UTF_8)) {
                    Score one = read(line.trim().split("\\s+"));
                    if (one != null && (best == null || one.number > best.number))
                        best = one;
                }
        } catch (IOException e) {
            return best;
        }
        return best;
    }

    private static Score read(String[] words) {
        int at = words[0].equals("arcade") || words[0].equals("optimized") ? 1 : 0; // (the first tables)
        if (words.length <= at || !words[at].matches("\\d{1,9}") || Integer.parseInt(words[at]) == 0)
            return null;
        Score one = new Score(Integer.parseInt(words[at]));
        if (at == 1)
            one.with.add("speed=" + words[0]);
        for (String word : words)
            if (word.contains("="))
                one.with.add(word);
        return one;
    }
}
