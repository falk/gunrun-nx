// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the shader presets as files, which librashader needs. Those that come with the app, and the
// player's own (RetroArch's .slangp) in one folder for every game (launcher/recomp-common/own_shaders.h), which no other
// app can open: they are brought in here, a pack as a .zip. Plain Java, for the checks on a PC.
package local.gunrun;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.stream.Stream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

final class Shaders {
    static final String PRESET = ".slangp", EVERY = "every-game.ini"; // (the games' own file for Use in every game)
    private static final String PARTS = ".+\\.(slangp|slang|inc|h|params|png|jpe?g|tga|bmp|txt|md)";

    // The app's own, and the player's. (The borders are in a folder beside the player's: slug_border.h)
    static File ours(File games) {
        return new File(games, "look/gunrun/shaders");
    }

    static File own(File games) {
        return new File(games, "look/shaders");
    }

    interface Source {
        InputStream open() throws IOException;
    }

    // The app's own as files, once for each of its versions
    static void unpack(Source zip, File games, String version) throws IOException {
        File to = ours(games), mark = new File(to.getParentFile(), "shaders.txt");
        own(games).mkdirs();
        if (mark.isFile() && version.equals(new String(Files.readAllBytes(mark.toPath()), StandardCharsets.UTF_8)))
            return;
        mark.delete();
        remove(to);
        try (InputStream in = zip.open()) {
            unzip(in, to);
        }
        Files.write(mark.toPath(), version.getBytes(StandardCharsets.UTF_8));
    }

    private static int unzip(InputStream from, File to) throws IOException {
        int count = 0;
        Path folder = to.toPath().toAbsolutePath().normalize();
        ZipInputStream zip = new ZipInputStream(from);
        for (ZipEntry one; (one = zip.getNextEntry()) != null;) {
            String name = one.getName().replace('\\', '/');
            Path file = folder.resolve(name.replaceAll("^/+", "")).normalize();
            if (one.isDirectory() || !file.startsWith(folder) || !name.toLowerCase(Locale.ROOT).matches(PARTS))
                continue;
            Files.createDirectories(file.getParent());
            Files.copy(zip, file, StandardCopyOption.REPLACE_EXISTING);
            count++;
        }
        return count;
    }

    // A file of the player's: a pack in a folder by its name, or a preset alone. False: it is neither
    static boolean add(Source from, String name, File folder) throws IOException {
        name = name.replaceAll("[/\\\\]", "_");
        String small = name.toLowerCase(Locale.ROOT);
        folder.mkdirs();
        if (!small.endsWith(".zip")) {
            if (!small.matches(PARTS))
                return false;
            try (InputStream in = from.open()) {
                Files.copy(in, new File(folder, name).toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
            return true;
        }
        File part = new File(folder, ".part"), to = new File(folder, name.substring(0, name.length() - 4).trim());
        try {
            remove(part);
            try (InputStream in = from.open()) {
                unzip(in, part);
            }
            if (presets(part).isEmpty())
                return false;
            File inside = part;
            for (File[] all = inside.listFiles(); all != null && all.length == 1 && all[0].isDirectory(); all = inside.listFiles())
                inside = all[0]; // (a pack is often in a folder of its own already)
            if (to.getName().isEmpty() || to.getName().startsWith("."))
                to = new File(folder, "shaders");
            remove(to);
            Files.move(inside.toPath(), to.toPath());
            return true;
        } finally {
            remove(part);
        }
    }

    // Every preset, by its path in the folder
    static List<String> presets(File folder) throws IOException {
        List<String> names = new ArrayList<>();
        if (!folder.isDirectory())
            return names;
        Path root = folder.toPath();
        try (Stream<Path> all = Files.walk(root)) {
            all.forEach(one -> {
                String name = root.relativize(one).toString().replace('\\', '/');
                if (name.toLowerCase(Locale.ROOT).endsWith(PRESET) && Files.isRegularFile(one))
                    names.add(name);
            });
        }
        names.sort(Comparator.comparing((String name) -> name.toLowerCase(Locale.ROOT)).thenComparing(name -> name));
        return names;
    }

    // What the player can take away again
    static List<String> entries(File folder) {
        List<String> names = new ArrayList<>();
        String[] all = folder.list();
        for (String one : all == null ? new String[0] : all)
            if (!one.equals(EVERY) && !one.startsWith("."))
                names.add(one);
        names.sort(String.CASE_INSENSITIVE_ORDER);
        return names;
    }

    static void remove(File file) throws IOException {
        File[] inside = Files.isSymbolicLink(file.toPath()) ? null : file.listFiles();
        for (File one : inside == null ? new File[0] : inside)
            remove(one);
        Files.deleteIfExists(file.toPath());
    }

    // Which one Your own draws with: "" the first one found
    static String chosen(File home) throws IOException {
        return Setup.value(home, "[shader]", "own");
    }

    static void choose(File home, String name) throws IOException {
        Setup.write(home, "[shader]", java.util.Map.of("own", name));
    }
}
