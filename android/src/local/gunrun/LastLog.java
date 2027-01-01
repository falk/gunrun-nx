// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: how the last start of a game went, in last-log.txt beside the games. It is written when the first
// screen comes back, after a crash too. Nothing sends it: the player can share it (LauncherActivity). In it are the
// phone's model, the Android version, and what the game and Android wrote about this app.
package local.gunrun;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayDeque;

final class LastLog {
    private static final int GAME = 30000, ANDROID = 200; // Letters of the game's own log, and lines of Android's
    // Without the permission for everyone's log Android gives an app only its own lines. These are the games', SDL's and
    // the ones about a crash
    private static final String[] LOGCAT = {"logcat", "-d", "-b", "main,crash", "-v", "time", "GunRun:V", "neogecomp:V",
        "SDL:V", "SDL/APP:V", "SDL/ERROR:V", "SDL/VIDEO:V", "SDL/RENDER:V", "SDL/AUDIO:V", "AndroidRuntime:E", "DEBUG:V",
        "libc:W", "linker:W", "*:S"};

    static File file(Context c) {
        return new File(LauncherActivity.gamesFolder(c), "last-log.txt");
    }

    // A game was started after it was written
    static boolean old(Context c) {
        File chosen = LauncherActivity.chosenFile(c);
        return chosen.isFile() && chosen.lastModified() > file(c).lastModified();
    }

    // ended: what the first screen found out about a crash, or null
    static void write(Activity c, String ended) throws IOException {
        StringBuilder all = new StringBuilder("GunRun ");
        try {
            all.append(c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName);
        } catch (PackageManager.NameNotFoundException e) {
            all.append("?");
        }
        Games.Game game = GameScreen.chosen(c);
        all.append("\n").append(Build.MANUFACTURER).append(" ").append(Build.MODEL).append(", Android ")
            .append(Build.VERSION.RELEASE).append("\n").append(game.title).append("\n");
        if (ended != null)
            all.append("\n").append(ended).append("\n");
        if (Build.VERSION.SDK_INT >= 30)
            for (ApplicationExitInfo one :
                c.getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(null, 0, 4))
                all.append("\n").append(one);
        File log = Game3Activity.log(Games.home(LauncherActivity.gamesFolder(c), game));
        if (log.isFile())
            all.append("\n\n-- ").append(log.getName()).append("\n").append(end(log));
        all.append("\n\n-- Android\n").append(android());
        // (names of the player's own files or accounts, if anything wrote one)
        String text = all.toString()
                          .replaceAll("content://\\S+", "content://...")
                          .replaceAll("/(storage|sdcard)/\\S+", "/$1/...")
                          .replaceAll("[\\w.+-]+@[\\w-]+\\.[\\w.]+", "...");
        Files.write(file(c).toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static String end(File log) throws IOException {
        try (RandomAccessFile in = new RandomAccessFile(log, "r")) {
            in.seek(Math.max(0, in.length() - GAME));
            byte[] text = new byte[(int) Math.min(GAME, in.length() - in.getFilePointer())];
            in.readFully(text);
            return new String(text, StandardCharsets.UTF_8);
        }
    }

    private static String android() {
        ArrayDeque<String> lines = new ArrayDeque<>();
        try {
            Process logcat = new ProcessBuilder(LOGCAT).redirectErrorStream(true).start();
            try (BufferedReader in =
                     new BufferedReader(new InputStreamReader(logcat.getInputStream(), StandardCharsets.UTF_8))) {
                for (String line; (line = in.readLine()) != null;) {
                    lines.add(line);
                    if (lines.size() > ANDROID)
                        lines.remove();
                }
            }
        } catch (IOException e) {
            lines.add(e.toString());
        }
        return String.join("\n", lines);
    }
}
