// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the pictures of the first screen, taken from the running game (GameScreen).
package local.gunrun;

import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Rect;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;

final class Pictures {
    // The largest 16:9 part in the middle: without the black bars beside the game
    static Rect middle(Rect screen) {
        int width = Math.min(screen.width(), screen.height() * 16 / 9);
        int height = Math.min(screen.height(), screen.width() * 9 / 16);
        int left = screen.left + (screen.width() - width) / 2;
        int top = screen.top + (screen.height() - height) / 2;
        return new Rect(left, top, left + width, top + height);
    }

    // Not a black screen between two scenes, nor a logo on one color: most of the points must differ from one another
    static boolean worthKeeping(Bitmap picture) {
        final int steps = 24;
        int light = 0, changes = 0, before = 0;
        for (int y = 0; y < steps; y++)
            for (int x = 0; x < steps; x++) {
                int color = picture.getPixel(
                    (2 * x + 1) * picture.getWidth() / (2 * steps), (2 * y + 1) * picture.getHeight() / (2 * steps));
                int now = (Color.red(color) + Color.green(color) + Color.blue(color)) / 3;
                light += now;
                if (Math.abs(now - before) > 6)
                    changes++;
                before = now;
            }
        int points = steps * steps;
        return light / points > 24 && changes > points / 3;
    }

    static void write(Bitmap picture, File file) {
        File part = new File(file.getPath() + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            picture.compress(Bitmap.CompressFormat.JPEG, 88, out);
        } catch (IOException e) {
            Log.w("GunRun", "picture", e);
            return;
        }
        part.renameTo(file);
    }
}
