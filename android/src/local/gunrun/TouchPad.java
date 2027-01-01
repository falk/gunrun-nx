// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the touch controls, drawn over the game. They are keys of the PC's default layout
// (games12/window.c, k_default_keys): arrows; Z, X, C for A (fire), B (jump), C (grenade); F1 the menu. Start adds a
// coin first, 3 then 1. The training tools have their usual keys, and their buttons are there while they are on in the
// game's menu. Fire held shoots again and again. A finger may slide between fire, jump and grenade. D is not
// there: these games do not use it. The small wheel at the top left opens the settings: drag a control to move it, tap
// one to choose it, then make it bigger or smaller (or all of them, with none chosen), change how opaque they are, turn
// auto-fire and the vibration on or off. Kept in the app's preferences (TouchLayout.save).
package local.gunrun;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.HapticFeedbackConstants;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

public class TouchPad extends View {
    // SDL 2 or SDL 3, whichever the game uses
    interface Keys {
        void key(int code, boolean down);
    }

    private static final int[] KEYS = {
        KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_1, KeyEvent.KEYCODE_F1,
        KeyEvent.KEYCODE_V, KeyEvent.KEYCODE_B, KeyEvent.KEYCODE_R, KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_BACKSLASH,
        KeyEvent.KEYCODE_DEL, KeyEvent.KEYCODE_O, KeyEvent.KEYCODE_P, KeyEvent.KEYCODE_N, KeyEvent.KEYCODE_M,
        KeyEvent.KEYCODE_COMMA, KeyEvent.KEYCODE_5};
    private static final int[] NAMES = {
        R.string.fire, R.string.jump, R.string.grenade, R.string.start, R.string.pause, R.string.weapon,
        R.string.special, R.string.rewind, R.string.fast_forward, R.string.point_set, R.string.point_back,
        R.string.step, R.string.resume, R.string.action, R.string.throw_weapon, R.string.melee, R.string.slug,
        R.string.stick};
    private static final String[] LETTERS = {"A", "B", "C"}; // (as the game's own menus and screens call them)
    private static final String[] LETTERS_XX = {"X", "A", "B"}; // (the console's)
    private static final int[] DIRS = {
        KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT};
    private static final int[] TOOLS = {R.string.smaller, R.string.bigger, R.string.fainter, R.string.stronger,
        R.string.auto_fire_on, R.string.vibration_on, R.string.defaults, R.string.done};
    private static final int HOLD = 280, SHOT = 50; // ms: until auto-fire begins, and its key down and up in turn
    private static final int GOLD = Color.rgb(255, 196, 64);
    private final Keys keys;
    private final SharedPreferences prefs;
    private TouchLayout layout;
    private final int[] finger = new int[TouchLayout.STICK]; // (-1: not held)
    private final TouchStick stick = new TouchStick();
    private int stickFinger = -1, shown; // shown: the directions the game has been told
    private int again; // the button that is pressed again and again
    private boolean againDown;
    private final Runnable autoFire = this::nextShot;
    // Settings: on or not, the chosen control (-1: all), the one being dragged and by which finger
    private boolean editing;
    private int chosen = -1, dragged = -1, dragFinger = -1;
    private final RectF[] tools = new RectF[TOOLS.length];
    private final Path arrow = new Path();
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
                        text = new Paint(Paint.ANTI_ALIAS_FLAG);

    public TouchPad(Context c, Keys keys, boolean six, boolean xx) {
        super(c);
        this.keys = keys;
        prefs = c.getSharedPreferences("touch", Context.MODE_PRIVATE);
        layout = TouchLayout.load(prefs.getString("layout", null));
        layout.six = six;
        layout.xx = xx;
        java.util.Arrays.fill(finger, -1);
        line.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        for (int i = 0; i < tools.length; i++)
            tools[i] = new RectF();
        setHapticFeedbackEnabled(true);
    }

    private float unit() {
        return Math.min(getWidth(), getHeight());
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        if (layout.fresh)
            layout.fit(w, h); // (the default, placed for this screen)
    }

    // The wheel that opens the settings: always at the top left, out of the game's way
    private float gearX() {
        return 0.06f * unit();
    }
    private float gearY() {
        return 0.07f * unit();
    }
    private float gearR() {
        return 0.045f * unit();
    }

    private void key(int code, boolean down) {
        keys.key(code, down);
    }

    private void buzz() {
        if (layout.vibrate)
            performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
    }

    private void press(int b, int id) {
        finger[b] = id;
        buzz();
        if (b == TouchLayout.START) { // (a coin, then Start: long enough each for the board to see, and apart)
            key(KeyEvent.KEYCODE_3, true);
            postDelayed(() -> key(KeyEvent.KEYCODE_3, false), 120);
            postDelayed(() -> key(KEYS[TouchLayout.START], true), 370);
            postDelayed(() -> key(KEYS[TouchLayout.START], false), 490);
            return;
        }
        key(KEYS[b], true);
        if (b == TouchLayout.FIRE && layout.autoFire || b == TouchLayout.STEP) {
            removeCallbacks(autoFire);
            again = b;
            againDown = true;
            postDelayed(autoFire, HOLD);
        }
    }

    private void nextShot() {
        againDown = !againDown;
        key(KEYS[again], againDown);
        postDelayed(autoFire, SHOT);
    }

    private void release(int b) {
        if (finger[b] < 0)
            return;
        finger[b] = -1;
        if (b == TouchLayout.START)
            return;
        if (b == again)
            removeCallbacks(autoFire);
        key(KEYS[b], false);
    }

    private void steer() {
        for (int i = 0; i < 4; i++)
            if (((stick.directions ^ shown) >> i & 1) != 0)
                key(DIRS[i], (stick.directions >> i & 1) != 0);
        shown = stick.directions;
    }

    private void releaseAll() {
        for (int b = 0; b < finger.length; b++)
            release(b);
        stickFinger = -1;
        stick.release();
        steer();
    }

    // Metal Slug XX's cheat is on: a button for it
    void callsSlug(boolean on) {
        if (layout.slug == on)
            return;
        release(TouchLayout.SLUG);
        layout.slug = on;
        invalidate();
    }

    // Out of the way of the game's menu, and back
    void show(boolean visible) {
        releaseAll();
        setVisibility(visible ? VISIBLE : GONE);
    }

    void tools(int on) {
        layout.tools = on;
        for (int b = 0; b < finger.length; b++)
            if (!layout.has(b))
                release(b);
        invalidate();
    }

    // Another window before the game: no finger's end is told any more
    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (!focus) {
            releaseAll();
            invalidate();
        }
    }

    private void save() {
        prefs.edit().putString("layout", layout.save()).apply();
    }

    private void tool(int t) {
        switch (t) {
            case 0:
                layout.scale(chosen, 1 / 1.12f);
                break;
            case 1:
                layout.scale(chosen, 1.12f);
                break;
            case 2:
                layout.opacity(-0.1f);
                break;
            case 3:
                layout.opacity(0.1f);
                break;
            case 4:
                layout.autoFire = !layout.autoFire;
                break;
            case 5:
                layout.vibrate = !layout.vibrate;
                break;
            case 6:
                layout.reset();
                layout.fit(getWidth(), getHeight());
                chosen = -1;
                break;
            case 7:
                editing = false;
                chosen = -1;
                save();
                break;
        }
        buzz();
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int a = e.getActionMasked(), idx = e.getActionIndex(), w = getWidth(), h = getHeight();
        boolean began = a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN;
        boolean ended =
            a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_POINTER_UP || a == MotionEvent.ACTION_CANCEL;
        invalidate();
        if (editing) {
            edit(e, began, ended);
            return true;
        }
        if (began) {
            int id = e.getPointerId(idx);
            float x = e.getX(idx), y = e.getY(idx);
            if (Math.hypot(x - gearX(), y - gearY()) <= 1.4f * gearR()) {
                releaseAll();
                editing = true;
                chosen = -1;
                buzz();
                return true;
            }
            int b = layout.hit(x, y, w, h, false);
            if (b >= 0) {
                if (finger[b] < 0)
                    press(b, id);
            } else if (x < w / 2f && stickFinger < 0) {
                stickFinger = id;
                int s = TouchLayout.STICK;
                stick.press(x, y, layout.x[s] * w, layout.y[s] * h, layout.r[s] * unit(), unit());
                steer();
            }
        } else if (a == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                int id = e.getPointerId(i);
                if (id == stickFinger) {
                    stick.drag(e.getX(i), e.getY(i), unit());
                    steer();
                    continue;
                }
                for (int b = 0; b <= TouchLayout.GRENADE; b++) {
                    if (finger[b] != id)
                        continue;
                    int to = layout.slide(b, e.getX(i), e.getY(i), w, h);
                    if (to != b && finger[to] < 0) {
                        release(b);
                        press(to, id);
                    }
                    break;
                }
            }
        } else if (ended) {
            if (a != MotionEvent.ACTION_POINTER_UP) {
                releaseAll();
                return true;
            }
            int id = e.getPointerId(idx);
            for (int b = 0; b < finger.length; b++)
                if (finger[b] == id)
                    release(b);
            if (id == stickFinger) {
                stickFinger = -1;
                stick.release();
                steer();
            }
        }
        return true;
    }

    private void edit(MotionEvent e, boolean began, boolean ended) {
        int idx = e.getActionIndex(), w = getWidth(), h = getHeight();
        if (began) {
            float x = e.getX(idx), y = e.getY(idx);
            for (int t = 0; t < tools.length; t++)
                if (tools[t].contains(x, y)) {
                    tool(t);
                    return;
                }
            chosen = layout.hit(x, y, w, h, true);
            if (chosen >= 0) {
                dragged = chosen;
                dragFinger = e.getPointerId(idx);
                buzz();
            }
        } else if (ended) {
            dragged = dragFinger = -1;
        } else if (dragged >= 0) {
            for (int i = 0; i < e.getPointerCount(); i++)
                if (e.getPointerId(i) == dragFinger)
                    layout.move(dragged, e.getX(i), e.getY(i), w, h);
        }
    }

    private static int white(float alpha) {
        return Color.argb((int) (255 * Math.min(1, alpha)), 255, 255, 255);
    }

    private void word(Canvas c, String s, float x, float y, float size, float widest) {
        text.setTextSize(size);
        float w = text.measureText(s);
        if (w > widest)
            text.setTextSize(size * widest / w);
        c.drawText(s, x, y + text.getTextSize() * 0.36f, text);
    }

    @Override
    protected void onDraw(Canvas c) {
        int w = getWidth(), h = getHeight();
        float u = unit(), alpha = editing ? Math.max(layout.alpha, 0.6f) : layout.alpha;
        line.setStrokeWidth(Math.max(3, u / 160));
        for (int i = 0; i < TouchLayout.STICK; i++) {
            if (!layout.has(i))
                continue;
            float x = layout.x[i] * w, y = layout.y[i] * h, r = layout.r[i] * u;
            boolean held = finger[i] >= 0, letter = i < LETTERS.length;
            fill.setColor(
                held ? Color.argb((int) (255 * Math.min(1, alpha + 0.3f)), 255, 196, 64) : white(0.4f * alpha));
            c.drawCircle(x, y, held ? 1.06f * r : r, fill);
            line.setColor(editing && i == chosen ? GOLD : white(alpha));
            c.drawCircle(x, y, held ? 1.06f * r : r, line);
            text.setColor(held ? Color.rgb(20, 18, 16) : white(alpha + 0.35f));
            word(c, getContext().getString(NAMES[i]), x, letter ? y - 0.1f * r : y, 0.5f * r, 1.6f * r);
            if (letter)
                word(c, (layout.xx ? LETTERS_XX : LETTERS)[i], x, y + 0.48f * r, 0.36f * r, r);
        }
        drawStick(c, layout.x[TouchLayout.STICK] * w, layout.y[TouchLayout.STICK] * h, layout.r[TouchLayout.STICK] * u,
            alpha);
        // The wheel
        fill.setColor(Color.argb(editing ? 200 : 70, 255, 255, 255));
        c.drawCircle(gearX(), gearY(), gearR(), fill);
        text.setColor(Color.argb(editing ? 255 : 160, 20, 18, 16));
        word(c, "⚙", gearX(), gearY(), 1.2f * gearR(), 2 * gearR());
        if (editing)
            drawSettings(c, w, h, u);
    }

    // Always there, so the thumb knows where to go; an arrow for each side, lit when the game is told that direction
    private void drawStick(Canvas c, float x, float y, float r, float alpha) {
        boolean held = stickFinger >= 0;
        if (held) {
            x = stick.x;
            y = stick.y;
        }
        fill.setColor(white((held ? 0.35f : 0.2f) * alpha));
        c.drawCircle(x, y, r, fill);
        line.setColor(editing && chosen == TouchLayout.STICK ? GOLD : white(held ? alpha : 0.7f * alpha));
        c.drawCircle(x, y, r, line);
        for (int i = 0; i < 4; i++) {
            float dx = i == 2 ? -1 : i == 3 ? 1 : 0, dy = i == 0 ? -1 : i == 1 ? 1 : 0;
            float tx = x + 0.86f * r * dx, ty = y + 0.86f * r * dy, bx = x + 0.64f * r * dx, by = y + 0.64f * r * dy,
                  half = 0.17f * r;
            arrow.rewind();
            arrow.moveTo(tx, ty);
            arrow.lineTo(bx + half * dy, by + half * dx);
            arrow.lineTo(bx - half * dy, by - half * dx);
            arrow.close();
            fill.setColor((shown >> i & 1) != 0 ? GOLD : white(alpha + 0.15f));
            c.drawPath(arrow, fill);
        }
        float kx = held ? stick.knobX : x, ky = held ? stick.knobY : y;
        fill.setColor(white(held ? 0.8f * alpha : 0.5f * alpha));
        c.drawCircle(kx, ky, 0.4f * r, fill);
    }

    // The settings' bar, in the middle of the screen, and what to do
    private void drawSettings(Canvas c, int w, int h, float u) {
        float bw = 0.19f * u, bh = 0.09f * u, gap = 0.015f * u, total = TOOLS.length * bw + (TOOLS.length - 1) * gap;
        float fits = Math.min(1f, w * 0.98f / total), left = (w - total * fits) / 2f, top = h * 0.30f;
        for (int t = 0; t < TOOLS.length; t++) {
            float x0 = left + t * (bw + gap) * fits;
            tools[t].set(x0, top, x0 + bw * fits, top + bh);
            fill.setColor(t == TOOLS.length - 1 ? Color.argb(230, 178, 40, 22) : Color.argb(220, 40, 36, 30));
            c.drawRoundRect(tools[t], bh / 5, bh / 5, fill);
            int label = t == 4 && !layout.autoFire ? R.string.auto_fire_off
                : t == 5 && !layout.vibrate        ? R.string.vibration_off
                                                   : TOOLS[t];
            text.setColor(Color.WHITE);
            word(c, getContext().getString(label), tools[t].centerX(), tools[t].centerY(), bh * 0.36f,
                bw * fits * 0.92f);
        }
        int percent = Math.round(layout.alpha * 100);
        String what = chosen >= 0
            ? getContext().getString(R.string.chosen, getContext().getString(NAMES[chosen]), percent)
            : getContext().getString(R.string.chosen_none, percent);
        word(c, getContext().getString(R.string.edit_help), w / 2f, top - 0.10f * u, 0.035f * u, 0.9f * w);
        word(c, what, w / 2f, top - 0.045f * u, 0.035f * u, 0.9f * w);
    }
}
