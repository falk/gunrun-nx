// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the saves a game has for its settings as they are now (recomp-common/state_slots.h). Plain Java,
// for the checks on a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

final class Saves {
    // 1, 2, X: mslug.slot is number 1, mslug-7.slot 7; 6: mslug6-7.slot; 3, 4, 5: state7.bin
    private static final Pattern NAME = Pattern.compile("[a-z0-9]+?(?:-(\\d+))?\\.slot|state(\\d+)\\.bin");

    static final String KINDS = "(turbo-)?(full|original)(-console)?";

    static final class Save {
        final File file;
        final int slot; // (0: where the player left off, 100: the autosave)
        final long when;
        final String where; // "Mission 2", "" not known
        // The version of 2, play area and machine it was made in: its folder's name (Setup.savesName)
        final boolean turbo, full, console;
        Save(File file, int slot) {
            this.file = file;
            this.slot = slot;
            long time = file.lastModified();
            String place = "";
            try {
                for (String line : Files.readAllLines(new File(file.getPath() + ".info").toPath(), StandardCharsets.UTF_8))
                    if (line.matches("when=\\d{1,12}"))
                        time = 1000 * Long.parseLong(line.substring(5));
                    else if (line.startsWith("where="))
                        place = line.substring(6);
            } catch (IOException e) {
                place = ""; // (none was written)
            }
            when = time;
            where = place.startsWith("Stage ") ? "Mission " + place.substring(6) : place; // (the first of 3, 4 and 5)
            String kind = file.getAbsoluteFile().getParentFile().getName();
            turbo = kind.startsWith("turbo-");
            full = kind.contains("full");
            console = kind.endsWith("-console");
        }
    }

    // Null: none
    static Save newest(File folder) {
        List<Save> all = in(folder);
        return all.isEmpty() ? null : all.get(0);
    }

    // A game's, of every version, play area and machine
    static List<Save> all(File home) {
        List<Save> found = new ArrayList<>();
        File[] kinds = new File(home, "saves").listFiles();
        for (File kind : kinds == null ? new File[0] : kinds)
            if (kind.getName().matches(KINDS))
                found.addAll(in(kind));
        return found;
    }

    // The newest first
    private static List<Save> in(File folder) {
        List<Save> found = new ArrayList<>();
        File[] all = folder.listFiles();
        for (File file : all == null ? new File[0] : all) {
            Matcher name = NAME.matcher(file.getName());
            if (!file.isFile() || !name.matches())
                continue;
            String slot = name.group(1) != null ? name.group(1) : name.group(2) != null ? name.group(2) : "1";
            found.add(new Save(file, Integer.parseInt(slot)));
        }
        found.sort((a, b) -> Long.compare(b.when, a.when));
        return found;
    }

    // The picture beside a save: its width, its height, then the color of each dot. Null: none
    static int[] picture(File save) {
        byte[] data;
        try {
            data = Files.readAllBytes(new File(save.getPath() + ".thumb").toPath());
        } catch (IOException e) {
            return null;
        }
        if (data.length < 12 || !new String(data, 0, 8, StandardCharsets.US_ASCII).equals("RCTHUMB1"))
            return null;
        int w = data[8] & 255 | (data[9] & 255) << 8, h = data[10] & 255 | (data[11] & 255) << 8;
        if (w < 1 || h < 1 || w > 1024 || h > 1024 || data.length < 12 + w * h * 3)
            return null;
        int[] made = new int[2 + w * h];
        made[0] = w;
        made[1] = h;
        for (int i = 2, at = 12; i < made.length; i++, at += 3)
            made[i] = 255 << 24 | (data[at] & 255) << 16 | (data[at + 1] & 255) << 8 | data[at + 2] & 255;
        return made;
    }

    // The mission the player reached in Metal Slug XX, from the game's own save (launcher/slug/xxgame.h, LastMission).
    // 0: none yet
    static int lastMission(File home) {
        File file = new File(home, "saves/" + SaveFiles.PROGRESS + "/58410972/00000001/MetalSlugXX.sav/ML_XBLA_Options");
        ByteBuffer words;
        try {
            words = ByteBuffer.wrap(file.length() == 1616 ? Files.readAllBytes(file.toPath()) : new byte[0]);
        } catch (IOException e) {
            return 0;
        }
        int sum = 0;
        for (int at = 4; at < words.limit(); at += 4)
            sum += words.getInt(at);
        int done = words.limit() == 1616 && words.getInt(0) == ~sum ? words.get(48) : 0;
        return done < 1 || done > 7 ? 0 : Math.min(done + 1, 7);
    }
}
