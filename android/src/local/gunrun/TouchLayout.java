// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: where the touch controls are and how big, apart from drawing (TouchPad) so it can be checked on a
// PC (tests/test_android_touch). Places are fractions of the screen's width and height, sizes of its short side, so a
// layout fits another screen or the other way round. Kept as one line of text in the app's preferences.
package local.gunrun;

import java.util.Locale;

final class TouchLayout {
    static final int FIRE = 0, JUMP = 1, GRENADE = 2, START = 3, PAUSE = 4, WEAPON = 5, SPECIAL = 6,
                     // The training tools' (slug_app.h)
                     REWIND = 7, FAST = 8, POINT_SET = 9, POINT_BACK = 10, STEP = 11, GO_ON = 12,
                     // Only Metal Slug XX's
                     ACTION = 13, THROW = 14, MELEE = 15, SLUG = 16,
                     STICK = 17, COUNT = 18;
    // The default. Fire, jump and grenade lie in an arc around the right thumb, fire and jump side by side, so it can
    // slide from one to the other; the stick rests where the left thumb falls. Start and the pause menu lie in the
    // black strips a 20:9 phone has beside the 16:9 picture (0.218 of the short side wide). Each: the edge it is
    // measured from (0 right, 1 left), the distance from it, the distance from the bottom (positive) or top (negative)
    // edge, and the radius, all in short sides (fit). The training tools' are small, at the top left, away from the
    // thumbs: those of a stopped game beside the wheel, the others under Start
    private static final float[][] DEFAULT = {
        {0, 0.140f, 0.200f, 0.130f},
        {0, 0.405f, 0.140f, 0.115f},
        {0, 0.215f, 0.465f, 0.105f},
        {1, 0.110f, -0.220f, 0.070f},
        {0, 0.110f, -0.095f, 0.065f},
        {0, 0.470f, 0.390f, 0.085f},
        {0, 0.110f, 0.690f, 0.080f},
        {1, 0.110f, -0.370f, 0.060f},
        {1, 0.250f, -0.370f, 0.060f},
        {1, 0.250f, -0.220f, 0.060f},
        {1, 0.390f, -0.220f, 0.060f},
        {1, 0.270f, -0.090f, 0.060f},
        {1, 0.410f, -0.090f, 0.060f},
        {0, 0.300f, 0.690f, 0.070f},
        {0, 0.650f, 0.270f, 0.070f},
        {0, 0.480f, 0.600f, 0.070f},
        {0, 0.275f, 0.890f, 0.060f},
        {1, 0.300f, 0.300f, 0.170f},
    };
    private static final int[] TOOL = {1, 4, 2, 2, 8, 8}; // whose button it is, from REWIND to GO_ON (slug_app.h)
    static final float MIN_R = 0.04f, MAX_R = 0.25f;
    final float[] x = new float[COUNT], y = new float[COUNT], r = new float[COUNT];
    boolean six; // Metal Slug 6: only it has the change of weapon and the special attack. Not in the saved line
    boolean xx, slug; // Metal Slug XX: 6's two and its own, and Call the Slug while that cheat is on
    int tools; // the training tools that are on: the sum of slug_app.h's. Not in the saved line either
    boolean fresh; // the default, not yet placed on a screen
    float alpha = 0.45f; // how opaque the controls are, 0.1 .. 1
    boolean vibrate = true;
    boolean autoFire = true; // fire held: shot after shot

    TouchLayout() {
        reset();
    }

    void reset() {
        fit(2400, 1080); // (a 20:9 phone, until the screen is known)
        alpha = 0.45f;
        vibrate = true;
        autoFire = true;
        fresh = true;
    }

    // The default places for a w x h screen
    void fit(int w, int h) {
        float u = Math.min(w, h);
        for (int i = 0; i < COUNT; i++) {
            float[] d = DEFAULT[i];
            float px = d[0] == 0 ? w - d[1] * u : d[1] * u, py = d[2] > 0 ? h - d[2] * u : -d[2] * u;
            x[i] = px / w;
            y[i] = py / h;
            r[i] = d[3];
        }
        fresh = false;
    }

    boolean has(int i) {
        if (i <= PAUSE || i == STICK)
            return true;
        if (i >= ACTION)
            return xx && (i != SLUG || slug);
        return i <= SPECIAL ? six || xx : (tools & TOOL[i - REWIND]) != 0;
    }

    // The button under a point of a w x h screen, or -1: the nearest whose circle, a little enlarged, holds it. With
    // `all` the stick counts too (the settings)
    int hit(float px, float py, int w, int h, boolean all) {
        float s = Math.min(w, h), best = Float.MAX_VALUE;
        int found = -1;
        for (int i = 0; i < (all ? COUNT : STICK); i++) {
            if (!has(i))
                continue;
            float dx = px - x[i] * w, dy = py - y[i] * h, reach = 1.3f * r[i] * s, d = (float) Math.hypot(dx, dy);
            if (d <= reach && d / r[i] < best) {
                best = d / r[i];
                found = i;
            }
        }
        return found;
    }

    // The button a finger that came down on `from` holds now: fire, jump and grenade are handed over as it slides onto
    // another of them, and kept in between; the others keep their finger
    int slide(int from, float px, float py, int w, int h) {
        if (from > GRENADE)
            return from;
        int to = hit(px, py, w, h, false);
        return to >= 0 && to <= GRENADE ? to : from;
    }

    // A control moved to a point, kept whole on the screen
    void move(int i, float px, float py, int w, int h) {
        float s = Math.min(w, h), rx = r[i] * s / w, ry = r[i] * s / h;
        x[i] = clamp(px / w, rx, 1 - rx);
        y[i] = clamp(py / h, ry, 1 - ry);
    }

    // One control (i >= 0) or all of them (i < 0) made bigger or smaller by a factor
    void scale(int i, float by) {
        for (int k = 0; k < COUNT; k++)
            if (i < 0 || k == i)
                r[k] = clamp(r[k] * by, MIN_R, MAX_R);
    }

    void opacity(float by) {
        alpha = clamp(alpha + by, 0.1f, 1f);
    }

    static float clamp(float v, float lo, float hi) {
        return v < lo ? lo : v > hi ? hi : v;
    }

    String save() {
        StringBuilder b = new StringBuilder("6");
        for (int i = 0; i < COUNT; i++)
            b.append(String.format(Locale.ROOT, " %.4f %.4f %.4f", x[i], y[i], r[i]));
        b.append(String.format(Locale.ROOT, " %.3f %d %d", alpha, vibrate ? 1 : 0, autoFire ? 1 : 0));
        return b.toString();
    }

    // What save() wrote; anything else (an older version's line, with other buttons, or a broken one) leaves the
    // default
    static TouchLayout load(String line) {
        TouchLayout t = new TouchLayout();
        if (line == null)
            return t;
        String[] p = line.trim().split("\\s+");
        // Older lines end sooner: 2 had neither the change of weapon nor the special attack, 3 not the latter, 4 not the
        // training tools, 5 not Metal Slug XX's own. What a line does not have keeps its default place
        int count = p[0].equals("2") ? 6 : p[0].equals("3") ? 7 : p[0].equals("4") ? 8 : p[0].equals("5") ? 14
            : p[0].equals("6") ? COUNT : -1;
        if (count < 0 || p.length != 1 + 3 * count + 3)
            return t;
        try {
            TouchLayout n = new TouchLayout();
            for (int from = 0; from < count; from++) {
                int i = from == count - 1 ? STICK : from; // (the stick is always the last)
                n.x[i] = clamp(Float.parseFloat(p[1 + 3 * from]), 0, 1);
                n.y[i] = clamp(Float.parseFloat(p[2 + 3 * from]), 0, 1);
                n.r[i] = clamp(Float.parseFloat(p[3 + 3 * from]), MIN_R, MAX_R);
            }
            int k = 1 + 3 * count;
            n.alpha = clamp(Float.parseFloat(p[k]), 0.1f, 1f);
            n.vibrate = !p[k + 1].equals("0");
            n.autoFire = !p[k + 2].equals("0");
            n.fresh = false;
            return n;
        } catch (NumberFormatException e) {
            return t;
        }
    }
}
