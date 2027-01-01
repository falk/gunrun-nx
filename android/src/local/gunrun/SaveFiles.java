// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the saves of all games as one zip, out of the app and in again. In it they lie as in the folder
// user of the PC's GunRun (mslug3/saves/full/state1.bin), so that a zip of that folder can be taken in, and this one
// unpacked there. Plain Java, for the checks on a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipOutputStream;

final class SaveFiles {
    static final String PROGRESS = "B13EBABEBABEBABE"; // Metal Slug XX's own saves, in the console's folders
    private static final Pattern PLACE = Pattern.compile("(?:.*/)?(mslug[2-6x]?|mslugxx)/saves/("
        + "(?:" + Saves.KINDS + ")/[A-Za-z0-9_-]+\\.[A-Za-z0-9_.-]+|score_attack\\.txt|" + PROGRESS
        + "(?:/[A-Za-z0-9_-][A-Za-z0-9_.-]*)+)");

    // "mslug3/saves/full/state1.bin", null: not a save
    private static String place(String name) {
        Matcher found = PLACE.matcher(name.replace('\\', '/'));
        if (!found.matches() || found.group(2).endsWith(".part") || found.group(2).endsWith(".new"))
            return null;
        if (found.group(2).startsWith("turbo-") && !found.group(1).equals("mslug2")
            || found.group(2).startsWith(PROGRESS) != found.group(1).equals("mslugxx")
                && !found.group(2).equals("score_attack.txt"))
            return null;
        return found.group(1) + "/saves/" + found.group(2);
    }

    // What belongs together: a save with its picture and its time, and all of XX's own
    private static String together(String place) {
        int own = place.indexOf(PROGRESS);
        return own > 0 ? place.substring(0, own) + PROGRESS : place.replaceAll("\\.(info|thumb)$", "");
    }

    private static void find(File folder, String name, Map<String, File> out) {
        File[] all = folder.listFiles();
        for (File one : all == null ? new File[0] : all)
            if (one.isDirectory())
                find(one, name + one.getName() + "/", out);
            else if (place(name + one.getName()) != null)
                out.put(name + one.getName(), one);
    }

    private static Map<String, File> here(File games) {
        Map<String, File> all = new LinkedHashMap<>();
        for (Games.Game game : Games.ALL)
            if (!game.id.equals("mslug2t"))
                find(new File(games, game.id + "/saves"), game.id + "/saves/", all);
        find(new File(games, "mslugxx/saves"), "mslugxx/saves/", all);
        return all;
    }

    static boolean any(File games) {
        return !here(games).isEmpty();
    }

    static void write(File games, OutputStream to) throws IOException {
        try (ZipOutputStream zip = new ZipOutputStream(to)) {
            for (Map.Entry<String, File> one : here(games).entrySet()) {
                ZipEntry entry = new ZipEntry(one.getKey());
                entry.setTime(one.getValue().lastModified());
                zip.putNextEntry(entry);
                Files.copy(one.getValue().toPath(), zip);
                zip.closeEntry();
            }
        }
    }

    // Everything in the zip that is a save, by what belongs together. ZipException: not a zip
    private static Map<String, Map<String, ZipEntry>> read(ZipFile zip) {
        Map<String, Map<String, ZipEntry>> all = new LinkedHashMap<>();
        for (Enumeration<? extends ZipEntry> each = zip.entries(); each.hasMoreElements();) {
            ZipEntry entry = each.nextElement();
            String place = entry.isDirectory() ? null : place(entry.getName());
            if (place != null)
                all.computeIfAbsent(together(place), key -> new LinkedHashMap<>()).put(place, entry);
        }
        return all;
    }

    // {how many saves it has, how many of them would replace one that is here}
    static int[] look(File file, File games) throws IOException {
        try (ZipFile zip = new ZipFile(file)) {
            int there = 0;
            Map<String, Map<String, ZipEntry>> all = read(zip);
            for (String one : all.keySet())
                if (new File(games, one).exists())
                    there++;
            return new int[] {all.size(), there};
        }
    }

    // How many were put in their place. replace: also where there is one already
    static int take(File file, File games, boolean replace) throws IOException {
        int count = 0;
        try (ZipFile zip = new ZipFile(file)) {
            for (Map.Entry<String, Map<String, ZipEntry>> one : read(zip).entrySet()) {
                File save = new File(games, one.getKey());
                if (save.exists() && !replace)
                    continue;
                // All of it beside the old one first: a damaged zip or a full phone leaves that as it was
                List<File[]> parts = new ArrayList<>();
                try {
                    for (Map.Entry<String, ZipEntry> each : one.getValue().entrySet()) {
                        File to = new File(games, each.getKey()), part = new File(to.getPath() + ".part");
                        Files.createDirectories(to.getParentFile().toPath());
                        parts.add(new File[] {part, to});
                        try (InputStream in = zip.getInputStream(each.getValue())) {
                            Files.copy(in, part.toPath(), StandardCopyOption.REPLACE_EXISTING);
                        }
                        part.setLastModified(each.getValue().getTime());
                    }
                    for (String beside : new String[] {".info", ".thumb"}) // (not the old one's)
                        new File(save.getPath() + beside).delete();
                    for (File[] move : parts)
                        Files.move(move[0].toPath(), move[1].toPath(), StandardCopyOption.REPLACE_EXISTING);
                } finally {
                    for (File[] left : parts)
                        left[0].delete();
                }
                count++;
            }
        }
        return count;
    }
}
