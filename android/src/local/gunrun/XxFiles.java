// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the player's own copy of Metal Slug XX. The PC launcher's code (libxxcopy.so) checks and unpacks it
// into game, puts the Leona add-on where the game looks for it (saves), and makes the scenery for the sides of the wide
// picture (saves/wide) from the tables this app brings along.
package local.gunrun;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

final class XxFiles {
    static final String GAME = "game", LEONA = "leona"; // What take answers when it knew the file

    interface Progress {
        void percent(int now);
    }

    static {
        System.loadLibrary("c++_shared");
        System.loadLibrary("xxcopy");
    }

    private static native String add(String file, String home, String tables, Progress progress);

    private static native String prepare(String home, String tables);

    private static native boolean settings(String home, boolean give);

    // What was changed in the game's own menu, put into settings.ini, the first screen's. With give also the other way
    // round, before a start. What neither changed since the last time stays
    static void settings(Context context, boolean give) throws IOException {
        if (!settings(home(context).getPath(), give))
            throw new IOException("cannot write the settings of Metal Slug XX");
    }

    static File home(Context context) {
        return Games.home(LauncherActivity.gamesFolder(context), Games.byId("mslugxx"));
    }

    // GAME, LEONA, or why it is neither
    static String take(Context context, File file, Progress progress) throws IOException {
        File home = home(context);
        home.mkdirs();
        return add(file.getPath(), home.getPath(), tables(context).getPath(), progress);
    }

    // Before each start. Empty, or what is wrong
    static String prepare(Context context) throws IOException {
        return prepare(home(context).getPath(), tables(context).getPath());
    }

    // The tables as files, copied out of the app once for each of its versions
    private static File tables(Context context) throws IOException {
        File folder = new File(context.getFilesDir(), "xx-tables"), mark = new File(context.getFilesDir(), "xx-tables.txt");
        String version;
        try {
            PackageInfo app = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            version = app.getLongVersionCode() + " " + app.lastUpdateTime;
        } catch (PackageManager.NameNotFoundException e) {
            throw new IOException(e);
        }
        if (mark.isFile() && new String(Files.readAllBytes(mark.toPath()), StandardCharsets.UTF_8).equals(version))
            return folder;
        mark.delete();
        folder.mkdirs();
        File[] old = folder.listFiles();
        if (old != null)
            for (File one : old)
                one.delete();
        String[] names = context.getAssets().list("xx");
        if (names == null || names.length == 0)
            throw new IOException("no tables for Metal Slug XX in this app");
        for (String name : names)
            try (InputStream in = context.getAssets().open("xx/" + name)) {
                Files.copy(in, new File(folder, name).toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
        Files.write(mark.toPath(), version.getBytes(StandardCharsets.UTF_8));
        return folder;
    }
}
