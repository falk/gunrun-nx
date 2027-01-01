// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: a metal plate to press, as on the PC's launcher. The large one has rivets and the gold letters.
package local.gunrun;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.View;

final class PlateButton extends View {
    private final float dp;
    private final boolean large;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint blocks = new Paint();
    private final TextPaint text = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final RectF at = new RectF();
    private String words = "";
    private boolean picked;

    PlateButton(Context context, boolean large) {
        super(context);
        this.large = large;
        dp = getResources().getDisplayMetrics().density;
        text.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        text.setTextSize(13.5f * dp);
        text.setTextAlign(Paint.Align.CENTER);
        setFocusable(true);
        setClickable(true);
        setDefaultFocusHighlightEnabled(false);
    }

    void show(String words) {
        this.words = words;
        setContentDescription(words);
        requestLayout();
        invalidate();
    }

    // One of several, a tab: its words in gold
    void pick(boolean picked) {
        this.picked = picked;
        setSelected(picked);
        invalidate();
    }

    @Override
    protected void onMeasure(int width, int height) {
        int wide = Math.round(text.measureText(words) + 28 * dp), high = Math.round((large ? 54 : 42) * dp);
        setMeasuredDimension(resolveSize(wide, width), resolveSize(high, height));
    }

    @Override
    protected void drawableStateChanged() {
        super.drawableStateChanged();
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        int color = large ? Arcade.RED : Arcade.BUTTON;
        if (isPressed())
            color = Arcade.mix(color, Color.WHITE, 0.2f);
        at.set(dp, dp, getWidth() - dp, getHeight() - dp);
        Arcade.plate(canvas, fill, at, color, dp, large);
        if (large) {
            float unit = Arcade.unit(words, getWidth() - 44 * dp, Math.round(3.6f * dp));
            Arcade.words(canvas, blocks, words, (getWidth() - Arcade.width(words) * unit) / 2,
                (getHeight() - 7 * unit) / 2, unit, 0);
        } else {
            text.setColor(picked ? Arcade.GOLD : isEnabled() ? Arcade.TEXT : Arcade.QUIET);
            float room = getWidth() - 12 * dp;
            canvas.drawText(TextUtils.ellipsize(words, text, room, TextUtils.TruncateAt.END).toString(),
                getWidth() / 2f, getHeight() / 2f - (text.ascent() + text.descent()) / 2, text);
        }
        if (isFocused()) {
            fill.setStyle(Paint.Style.STROKE);
            fill.setStrokeWidth(2 * dp);
            fill.setColor(Arcade.GOLD);
            canvas.drawRoundRect(at, 4 * dp, 4 * dp, fill);
            fill.setStyle(Paint.Style.FILL);
        }
    }
}
