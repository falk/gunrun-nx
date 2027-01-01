// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: one game on the first screen, a tall strip as in the PC launcher's Library (select_row in
// launcher/recomp-common/launcher/src/app.cpp): a picture of the player's own last game (GameScreen.takePictures), the
// game's number, a shutter down while its files are missing, and the first player's marker over the one picked.
package local.gunrun;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.View;

final class GameSlot extends View {
    private static final int BLUE = Color.rgb(70, 168, 255);
    private static final float MARKER = 34, FOOT = 28; // dp, over the strip and under it
    private final float dp;
    private final String title, sign;
    private final int color;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint blocks = new Paint();
    private final TextPaint text = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final RectF strip = new RectF();
    private final Rect part = new Rect();
    private Bitmap picture;
    private boolean ready, picked;

    // sign: 1, 2, X ... color: behind it, before there is a picture
    GameSlot(Context context, String title, String sign, int color) {
        super(context);
        this.title = title;
        this.sign = sign;
        this.color = color;
        dp = getResources().getDisplayMetrics().density;
        setFocusable(true);
        setClickable(true);
        setDefaultFocusHighlightEnabled(false); // The marker shows it
        setMinimumHeight(Math.round(190 * dp));
    }

    void show(String line, boolean ready, boolean picked) {
        this.ready = ready;
        this.picked = picked;
        setSelected(picked);
        setContentDescription(title + ". " + line);
        invalidate();
    }

    void setPicture(Bitmap picture) {
        this.picture = picture;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float edge = 6 * dp, side = 4.5f * dp, width = getWidth();
        float room = getHeight() - (MARKER + FOOT) * dp - 2 * edge;
        float high = Math.min(room, (width - 2 * side) * 3.5f);
        float top = MARKER * dp + edge + (room - high) * 0.4f;
        strip.set(side, top, width - side, top + high);
        // One long plate behind all of them: each slot draws its part, a little past its sides
        RectF plate = new RectF(-9 * dp, top - edge, width + 9 * dp, strip.bottom + edge);
        Arcade.plate(canvas, fill, plate, Color.rgb(58, 56, 44), dp, false);
        drawScene(canvas);
        if (!ready)
            drawShutter(canvas);
        drawNumber(canvas);
        drawFrame(canvas);
        if (picked)
            drawMarker(canvas, top - edge);
        text.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        text.setTextAlign(Paint.Align.CENTER);
        text.setTextSize(12.5f * dp);
        text.setColor(picked ? Arcade.GOLD : ready ? Arcade.TEXT : Arcade.QUIET);
        String name = text.measureText(title) <= width ? title : title.replace("Metal ", "");
        canvas.drawText(TextUtils.ellipsize(name, text, width, TextUtils.TruncateAt.END).toString(), width / 2,
            strip.bottom + edge + 19 * dp, text);
    }

    private void drawScene(Canvas canvas) {
        fill.setShader(null);
        fill.setColor(Color.WHITE);
        int light = picked ? 255 : 168; // Dimmed unless it is the one picked
        if (picture == null) {
            int from = Arcade.mix(Color.BLACK, color, light / 255f);
            fill.setShader(new LinearGradient(
                0, strip.top, 0, strip.bottom, from, Color.rgb(16, 16, 10), Shader.TileMode.CLAMP));
            canvas.drawRect(strip, fill);
            return;
        }
        // Around the player, who mostly walks left of the middle; without the score and the credits at top and foot
        int high = picture.getHeight() * 80 / 100;
        int wide = Math.min(picture.getWidth(), Math.round(high * strip.width() / strip.height()));
        int left = Math.max(0, Math.round(picture.getWidth() * 0.31f - wide / 2f));
        int above = picture.getHeight() * 11 / 100;
        part.set(left, above, left + wide, above + high);
        fill.setColorFilter(new PorterDuffColorFilter(Color.rgb(light, light, light), PorterDuff.Mode.MULTIPLY));
        canvas.drawBitmap(picture, part, strip, fill);
        fill.setColorFilter(null);
    }

    private void drawShutter(Canvas canvas) {
        float slat = 12 * dp;
        canvas.save();
        canvas.clipRect(strip);
        for (float y = strip.bottom - slat; y > strip.top - slat; y -= slat) {
            fill.setColor(Color.WHITE);
            fill.setShader(new LinearGradient(0, y, 0, y + slat, Color.rgb(134, 132, 116), Color.rgb(74, 73, 62),
                Shader.TileMode.CLAMP));
            canvas.drawRect(strip.left, y, strip.right, y + slat, fill);
            fill.setShader(null);
            fill.setColor(Color.rgb(30, 29, 23));
            canvas.drawRect(strip.left, y + slat - 1.5f * dp, strip.right, y + slat, fill);
        }
        Arcade.stripe(canvas, fill, strip.left, strip.bottom - 8 * dp, strip.right, strip.bottom);
        if (!picked) {
            fill.setColor(Color.argb(90, 0, 0, 0));
            canvas.drawRect(strip, fill);
        }
        canvas.restore();
    }

    private void drawNumber(Canvas canvas) {
        float unit = Math.max(2, Math.round(strip.width() / 22));
        fill.setColor(Color.WHITE);
        fill.setShader(new LinearGradient(0, strip.bottom - unit * 13, 0, strip.bottom, Color.TRANSPARENT,
            Color.argb(190, 0, 0, 0), Shader.TileMode.CLAMP));
        canvas.drawRect(strip.left, strip.bottom - unit * 13, strip.right, strip.bottom, fill);
        fill.setShader(null);
        Arcade.words(canvas, blocks, sign, strip.centerX() - Arcade.width(sign) * unit / 2,
            strip.bottom - unit * 7 - 14 * dp, unit, picked ? 0 : Color.rgb(190, 176, 130));
    }

    private void drawFrame(Canvas canvas) {
        fill.setStyle(Paint.Style.STROKE);
        fill.setStrokeWidth((picked ? 3 : 1.5f) * dp);
        fill.setColor(picked ? Color.rgb(255, 236, 130) : Color.rgb(20, 19, 12));
        canvas.drawRect(strip, fill);
        if (picked) {
            fill.setStrokeWidth(1.5f * dp);
            fill.setColor(Color.rgb(206, 60, 22));
            float out = 2.2f * dp;
            canvas.drawRect(strip.left - out, strip.top - out, strip.right + out, strip.bottom + out, fill);
        }
        fill.setStyle(Paint.Style.FILL);
    }

    private void drawMarker(Canvas canvas, float foot) {
        float unit = Math.max(2, Math.round(2.2f * dp)), middle = getWidth() / 2f, half = 8 * dp;
        float left = middle - Arcade.width("1P") * unit / 2;
        Arcade.words(canvas, blocks, "1P", left, foot - 14 * dp - 7 * unit, unit, BLUE);
        Path arrow = new Path();
        arrow.moveTo(middle - half, foot - 10 * dp);
        arrow.lineTo(middle + half, foot - 10 * dp);
        arrow.lineTo(middle, foot - 2 * dp);
        arrow.close();
        fill.setColor(BLUE);
        canvas.drawPath(arrow, fill);
    }
}
