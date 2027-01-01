// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the player's pictures. Screenshots and videos (shared/slug_capture.cpp) are finished in a folder of
// the app, which no other app can open: from there they go to the phone's own, Pictures/GunRun and Movies/GunRun. And
// the other way round: a picture of the player's becomes a border around the game (shaders/common/slug_border.h).
package local.gunrun;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.FileObserver;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.util.Log;
import android.widget.Toast;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

final class Media {
    static final int BORDER = 0x6b; // The question for a picture, and its answer
    private static FileObserver observer; // (one nobody holds stops)

    // The folders the game is told, and the ones that wait in them since last time
    static void start(Activity activity, File games) {
        File captures = captures(games), borders = borders(games);
        captures.mkdirs();
        borders.mkdirs();
        GameScreen.variable("SLUG_CAPTURES", captures.getPath());
        Context app = activity.getApplicationContext();
        try {
            PackageInfo its = app.getPackageManager().getPackageInfo(app.getPackageName(), 0);
            Shaders.unpack(() -> app.getAssets().open("shaders.zip"), games, its.getLongVersionCode() + " " + its.lastUpdateTime);
        } catch (IOException | PackageManager.NameNotFoundException e) { // (the game says that its shader isn't there)
            Log.e("GunRun", "shaders", e);
        }
        // (the borders folder is the one beside the player's own shaders)
        GameScreen.variable("NEOGECOMP_SHADERS", Shaders.ours(games).getPath());
        GameScreen.variable("RECOMP_SHADERS", Shaders.own(games).getPath());
        observer = new FileObserver(captures, FileObserver.MOVED_TO) { // (a finished one gets its name last)
            @Override
            public void onEvent(int event, String name) {
                keep(app, games);
            }
        };
        observer.startWatching();
        new Thread(() -> {
            ours(app, borders);
            keep(app, games);
        }).start();
    }

    private static File captures(File games) {
        return new File(games, "Recordings");
    }

    private static File borders(File games) {
        return new File(games, "look/borders");
    }

    // The borders that come with the app
    private static void ours(Context c, File borders) {
        try {
            for (String name : c.getAssets().list("borders")) {
                File to = new File(borders, name);
                if (to.exists())
                    continue;
                try (InputStream in = c.getAssets().open("borders/" + name)) {
                    Files.copy(in, to.toPath());
                }
            }
        } catch (IOException e) {
            Log.e("GunRun", "borders", e);
        }
    }

    // Every finished screenshot and video into the phone's own folders. (Recorded runs, .slugrun, stay)
    static synchronized void keep(Context c, File games) {
        File[] all = captures(games).listFiles();
        for (File file : all == null ? new File[0] : all) {
            boolean video = file.getName().endsWith(".mp4");
            if (!video && !file.getName().endsWith(".png"))
                continue;
            ContentResolver to = c.getContentResolver();
            ContentValues is = new ContentValues();
            is.put(MediaStore.MediaColumns.DISPLAY_NAME, file.getName());
            is.put(MediaStore.MediaColumns.MIME_TYPE, video ? "video/mp4" : "image/png");
            is.put(MediaStore.MediaColumns.RELATIVE_PATH, video ? "Movies/GunRun" : "Pictures/GunRun");
            is.put(MediaStore.MediaColumns.IS_PENDING, 1);
            Uri at = null;
            try {
                at = to.insert(video ? MediaStore.Video.Media.EXTERNAL_CONTENT_URI
                                     : MediaStore.Images.Media.EXTERNAL_CONTENT_URI, is);
                if (at == null)
                    throw new IOException("no place for " + file);
                try (OutputStream out = to.openOutputStream(at)) {
                    Files.copy(file.toPath(), out);
                }
                is.clear();
                is.put(MediaStore.MediaColumns.IS_PENDING, 0);
                to.update(at, is, null, null);
                file.delete();
            } catch (IOException | RuntimeException e) { // It stays, and is tried again
                Log.e("GunRun", "keep", e);
                if (at != null)
                    to.delete(at, null, null);
            }
        }
    }

    // "Open the folder"
    static void show(Activity activity) {
        try {
            activity.startActivity(new Intent(Intent.ACTION_VIEW, MediaStore.Images.Media.EXTERNAL_CONTENT_URI));
        } catch (ActivityNotFoundException e) {
            Toast.makeText(activity, R.string.media_where, Toast.LENGTH_LONG).show();
        }
    }

    static void askBorder(Activity activity) {
        try {
            activity.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                                                .addCategory(Intent.CATEGORY_OPENABLE)
                                                .setType("image/*")
                                                .putExtra(Intent.EXTRA_MIME_TYPES,
                                                    new String[] {"image/png", "image/jpeg"}), BORDER);
        } catch (ActivityNotFoundException e) {
            Log.e("GunRun", "border", e);
        }
    }

    // The picture chosen, or none
    static void answered(Activity activity, File games, int question, Intent answer) {
        Uri from = question == BORDER && answer != null ? answer.getData() : null;
        if (from == null)
            return;
        Context app = activity.getApplicationContext();
        new Thread(() -> {
            File to = new File(borders(games), name(app, from)), part = new File(to.getPath() + ".part");
            boolean good = true;
            try (InputStream in = app.getContentResolver().openInputStream(from)) {
                if (in == null)
                    throw new FileNotFoundException(from.toString());
                Files.copy(in, part.toPath(), StandardCopyOption.REPLACE_EXISTING);
                Files.move(part.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
            } catch (IOException | RuntimeException e) {
                Log.e("GunRun", "border", e);
                part.delete();
                good = false;
            }
            int words = good ? R.string.border_added : R.string.border_not_added;
            activity.runOnUiThread(() -> Toast.makeText(app, words, Toast.LENGTH_LONG).show());
        }).start();
    }

    private static String name(Context c, Uri from) {
        String name = null;
        try (Cursor one = c.getContentResolver().query(from, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (one != null && one.moveToFirst())
                name = one.getString(0);
        }
        name = (name == null ? "border" : name).replaceAll("[^\\p{L}\\p{N} ._()-]", "_");
        if (!name.toLowerCase(java.util.Locale.ROOT).matches(".+\\.(png|jpe?g)"))
            name += "image/png".equals(c.getContentResolver().getType(from)) ? ".png" : ".jpg";
        return name;
    }
}
