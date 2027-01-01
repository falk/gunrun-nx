// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the stick under the left thumb, apart from drawing (TouchPad) so it can be checked on a PC
// (tests/test_android_touch). Lengths in pixels; u is the screen's short side.
package local.gunrun;

final class TouchStick {
    static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8;
    float x, y; // its middle while it is held
    float knobX, knobY;
    int directions; // UP ... RIGHT, together

    // A finger comes down. On the stick or near it, the stick stays where it rests, so its edge already gives a
    // direction; farther away it comes to the finger.
    void press(float px, float py, float restX, float restY, float radius, float u) {
        boolean near = Math.hypot(px - restX, py - restY) <= 1.35f * radius;
        x = near ? restX : px;
        y = near ? restY : py;
        drag(px, py, u);
    }

    void drag(float px, float py, float u) {
        knobX = px;
        knobY = py;
        float dx = px - x, dy = py - y, d = (float) Math.hypot(dx, dy), most = 0.12f * u;
        directions = d < 0.035f * u ? 0 : of(dx, dy);
        if (d > most) {
            x = px - dx * most / d;
            y = py - dy * most / d;
        } // (it follows the thumb: turning back takes a short way)
    }

    void release() {
        directions = 0;
    }

    // Eight directions. Ahead reaches farther down than up: the soldier crawls instead of running when a thumb only
    // sinks a little.
    private static int of(float dx, float dy) {
        float ax = Math.abs(dx), ay = Math.abs(dy);
        int out = 0;
        if (dy < 0 && ay > 0.41f * ax)
            out |= UP;
        if (dy > 0 && ay > 0.62f * ax)
            out |= DOWN;
        if (ax > 0.41f * ay)
            out |= dx < 0 ? LEFT : RIGHT;
        return out;
    }
}
