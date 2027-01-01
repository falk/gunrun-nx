// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the look of the PC's launcher, drawn as there (launcher/recomp-common/launcher/src/ui.cpp and
// shared/look/recomp-common/arcade_font.h): the gold block letters, the camouflage, the metal plates and the stripe.
package local.gunrun;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;

final class Arcade {
    static final int GROUND = Color.rgb(24, 24, 16), PANEL = Color.rgb(38, 39, 28), BUTTON = Color.rgb(61, 64, 44);
    static final int RED = Color.rgb(184, 40, 24), GOLD = Color.rgb(255, 181, 46), TEXT = Color.rgb(240, 236, 220);
    static final int QUIET = Color.rgb(176, 172, 150);
    private static final String LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?.,'-:()/&+";
    // Each letter's width and its seven rows, a bit for each block
    private static final int[][] GLYPHS = {
        {6, 30, 51, 51, 63, 51, 51, 51}, {6, 31, 51, 51, 31, 51, 51, 31}, {6, 62, 3, 3, 3, 3, 3, 62},
        {6, 31, 51, 51, 51, 51, 51, 31}, {6, 63, 3, 3, 31, 3, 3, 63}, {6, 63, 3, 3, 31, 3, 3, 3},
        {6, 62, 3, 3, 59, 51, 51, 62}, {6, 51, 51, 51, 63, 51, 51, 51}, {4, 15, 6, 6, 6, 6, 6, 15},
        {6, 56, 48, 48, 48, 51, 51, 30}, {6, 51, 27, 15, 7, 15, 27, 51}, {6, 3, 3, 3, 3, 3, 3, 63},
        {7, 99, 119, 127, 107, 99, 99, 99}, {6, 51, 55, 63, 59, 51, 51, 51}, {6, 30, 51, 51, 51, 51, 51, 30},
        {6, 31, 51, 51, 31, 3, 3, 3}, {6, 30, 51, 51, 51, 51, 30, 56}, {6, 31, 51, 51, 31, 15, 27, 51},
        {6, 62, 3, 3, 30, 48, 48, 31}, {6, 63, 12, 12, 12, 12, 12, 12}, {6, 51, 51, 51, 51, 51, 51, 30},
        {6, 51, 51, 51, 51, 51, 30, 12}, {7, 99, 99, 99, 107, 127, 119, 99}, {6, 51, 51, 30, 12, 30, 51, 51},
        {6, 51, 51, 51, 30, 12, 12, 12}, {6, 63, 48, 24, 12, 6, 3, 63}, {6, 30, 51, 59, 63, 55, 51, 30},
        {4, 6, 7, 6, 6, 6, 6, 15}, {6, 30, 51, 48, 24, 12, 6, 63}, {6, 30, 51, 48, 28, 48, 51, 30},
        {6, 24, 28, 30, 27, 63, 24, 24}, {6, 63, 3, 31, 48, 48, 51, 30}, {6, 30, 3, 3, 31, 51, 51, 30},
        {6, 63, 51, 48, 24, 12, 12, 12}, {6, 30, 51, 51, 30, 51, 51, 30}, {6, 30, 51, 51, 62, 48, 48, 30},
        {2, 3, 3, 3, 3, 3, 0, 3}, {6, 30, 51, 48, 24, 12, 0, 12}, {2, 0, 0, 0, 0, 0, 3, 3}, {2, 0, 0, 0, 0, 3, 3, 1},
        {2, 3, 3, 1, 0, 0, 0, 0}, {4, 0, 0, 0, 15, 0, 0, 0}, {2, 0, 3, 3, 0, 3, 3, 0}, {3, 6, 3, 3, 3, 3, 3, 6},
        {3, 3, 6, 6, 6, 6, 6, 3}, {6, 48, 24, 24, 12, 6, 6, 3}, {6, 14, 27, 27, 14, 59, 27, 46},
        {6, 0, 12, 12, 63, 12, 12, 0}
    };
    private static final int[] ROWS = {0xFFFFFCCE, 0xFFFFEE82, 0xFFFFD946, 0xFFFFBA26, 0xFFFA921A, 0xFFE96614,
        0xFFC83E12};
    private static final int EDGE = Color.rgb(36, 14, 6);

    private static int[] glyph(char letter) {
        int at = LETTERS.indexOf(Character.toUpperCase(letter));
        return at < 0 ? null : GLYPHS[at];
    }

    // In blocks
    static int width(String words) {
        int x = 0;
        for (char letter : words.toCharArray()) {
            int[] glyph = glyph(letter);
            x += glyph == null ? 4 : glyph[0] + 1;
        }
        return Math.max(0, x - 1);
    }

    // The largest whole block, up to `most`, with which the words fit
    static float unit(String words, float room, float most) {
        return Math.max(1, (float) Math.floor(Math.min(most, room / Math.max(1, width(words)))));
    }

    // color: 0 for the gold
    static void words(Canvas canvas, Paint paint, String words, float left, float top, float unit, int color) {
        float edge = Math.max(1, Math.round(unit * 0.6f)), drop = Math.max(1, Math.round(unit * 0.5f));
        paint.setShader(null);
        for (int pass = 0; pass < 2; pass++) { // The dark edge under all of it, then the letters
            float x = Math.round(left), y = Math.round(top);
            for (char letter : words.toCharArray()) {
                int[] glyph = glyph(letter);
                for (int block = 0; glyph != null && block < 7 * glyph[0]; block++) {
                    int row = block / glyph[0], column = block % glyph[0];
                    if ((glyph[row + 1] >> column & 1) == 0)
                        continue;
                    float a = x + column * unit, b = y + row * unit;
                    paint.setColor(pass == 0 ? EDGE : color != 0 ? color : ROWS[row]);
                    if (pass == 0)
                        canvas.drawRect(a - edge, b - edge, a + unit + edge, b + unit + edge + drop, paint);
                    else
                        canvas.drawRect(a, b, a + unit, b + unit, paint);
                }
                x += (glyph == null ? 4 : glyph[0] + 1) * unit;
            }
        }
    }

    static int mix(int color, int other, float part) {
        return Color.rgb(Math.round(Color.red(color) + (Color.red(other) - Color.red(color)) * part),
            Math.round(Color.green(color) + (Color.green(other) - Color.green(color)) * part),
            Math.round(Color.blue(color) + (Color.blue(other) - Color.blue(color)) * part));
    }

    static void plate(Canvas canvas, Paint paint, RectF at, int color, float dp, boolean riveted) {
        float line = Math.max(1, 1.5f * dp), round = 4 * dp;
        paint.setShader(null);
        paint.setColor(mix(color, Color.BLACK, 0.55f));
        canvas.drawRoundRect(at, round, round, paint);
        paint.setColor(mix(color, Color.WHITE, 0.16f));
        canvas.drawRoundRect(at.left + line, at.top + line, at.right - line, at.bottom - line, round, round, paint);
        paint.setColor(color);
        canvas.drawRoundRect(at.left + line, at.top + 2 * line, at.right - line, at.bottom - line, round, round, paint);
        if (!riveted)
            return;
        float in = 8 * dp, radius = 2.2f * dp;
        for (int corner = 0; corner < 4; corner++) {
            float x = corner % 2 == 0 ? at.left + in : at.right - in;
            float y = corner < 2 ? at.top + in : at.bottom - in;
            paint.setColor(Color.argb(130, 0, 0, 0));
            canvas.drawCircle(x, y + 1, radius + 1, paint);
            paint.setColor(Color.rgb(150, 146, 118));
            canvas.drawCircle(x, y, radius, paint);
            paint.setColor(Color.rgb(222, 216, 184));
            canvas.drawCircle(x - radius * 0.3f, y - radius * 0.3f, radius * 0.45f, paint);
        }
    }

    // Black and yellow
    static void stripe(Canvas canvas, Paint paint, float left, float top, float right, float bottom) {
        float tall = bottom - top;
        canvas.save();
        canvas.clipRect(left, top, right, bottom);
        paint.setShader(null);
        paint.setColor(Color.rgb(24, 20, 12));
        canvas.drawRect(left, top, right, bottom, paint);
        paint.setColor(Color.rgb(236, 172, 36));
        Path bars = new Path();
        for (float x = left - tall; x < right; x += tall * 4) {
            bars.moveTo(x + tall, top);
            bars.lineTo(x + tall * 3, top);
            bars.lineTo(x + tall * 2, bottom);
            bars.lineTo(x, bottom);
            bars.close();
        }
        canvas.drawPath(bars, paint);
        canvas.restore();
    }

    private static float corner(int x, int y, int seed) {
        int h = x * 374761393 + y * 668265263 + seed;
        h = (h ^ (h >>> 13)) * 1274126177;
        return ((h ^ (h >>> 16)) & 0xffff) / 65535f;
    }

    private static float noise(float x, float y, int seed) {
        int left = (int) x, top = (int) y;
        float fx = x - left, fy = y - top;
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        float above = corner(left, top, seed) * (1 - fx) + corner(left + 1, top, seed) * fx;
        float below = corner(left, top + 1, seed) * (1 - fx) + corner(left + 1, top + 1, seed) * fx;
        return above * (1 - fy) + below * fy;
    }

    // A picture that is drawn once for its size: the ground of the screen, or a plate
    abstract static class Drawn extends Drawable {
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        @Override
        public void setAlpha(int alpha) {}
        @Override
        public void setColorFilter(ColorFilter filter) {}
        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }

    static Drawable camouflage(float dp) {
        return new Drawn() {
            private Bitmap blocks; // A point for each block
            private final Paint sharp = new Paint();

            @Override
            protected void onBoundsChange(Rect now) {
                int columns = (int) (now.width() / (10 * dp)) + 1, rows = (int) (now.height() / (10 * dp)) + 1;
                blocks = Bitmap.createBitmap(columns, rows, Bitmap.Config.ARGB_8888);
                for (int y = 0; y < rows; y++)
                    for (int x = 0; x < columns; x++)
                        blocks.setPixel(x, y, noise(x / 15f, y / 8f, 7) > 0.58f ? Color.rgb(30, 32, 20)
                                : noise(x / 13f, y / 7f, 91) > 0.62f            ? Color.rgb(18, 18, 12)
                                                                                : GROUND);
            }

            @Override
            public void draw(Canvas canvas) {
                sharp.setFilterBitmap(false);
                Rect at = getBounds();
                RectF to = new RectF(at.left, at.top, at.left + blocks.getWidth() * 10 * dp,
                    at.top + blocks.getHeight() * 10 * dp);
                canvas.drawBitmap(blocks, null, to, sharp);
            }
        };
    }

    static Drawable panel(float dp) {
        return new Drawn() {
            @Override
            public void draw(Canvas canvas) {
                plate(canvas, paint, new RectF(getBounds()), PANEL, dp, true);
            }
        };
    }
}
