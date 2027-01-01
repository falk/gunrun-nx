// The touch controls of the Android app (android/src/local/gunrun/TouchLayout.java, TouchStick.java), on a PC:
// run_touch_test.py.
package local.gunrun;

public class TouchLayoutTest {
    static final String[] NAMES = {"FIRE", "JUMP", "GRENADE", "START", "PAUSE", "WEAPON", "SPECIAL", "REWIND",
        "FAST", "SET", "BACK", "STEP", "RESUME", "ACTION", "THROW", "MELEE", "SLUG", "STICK"};
    static int failed = 0;
    static void check(boolean ok, String what) {
        if (!ok)
            failed++;
        System.out.println((ok ? "ok   " : "FAIL ") + what);
    }

    static void screen(int w, int h) {
        float u = Math.min(w, h);
        TouchLayout t = new TouchLayout();
        t.six = t.xx = t.slug = true;
        t.tools = 15;
        t.fit(w, h);
        String on = " (" + w + "x" + h + ")";
        boolean inside = true, apart = true, centres = true, clearOfGear = true;
        for (int i = 0; i < TouchLayout.COUNT; i++) {
            float x = t.x[i] * w, y = t.y[i] * h, r = t.r[i] * u;
            inside &= x - r >= 0 && x + r <= w && y - r >= 0 && y + r <= h;
            centres &= t.hit(x, y, w, h, true) == i;
            clearOfGear &= Math.hypot(x - 0.06f * u, y - 0.07f * u) > r + 0.045f * u;
            for (int k = i + 1; k < TouchLayout.COUNT; k++)
                apart &= Math.hypot(x - t.x[k] * w, y - t.y[k] * h) >= r + t.r[k] * u;
        }
        check(inside, "every control is whole on the screen" + on);
        check(apart, "no two controls overlap" + on);
        check(centres, "a control's centre hits that control" + on);
        check(clearOfGear, "nothing covers the settings wheel" + on);
        float sx = t.x[TouchLayout.STICK] * w, sy = t.y[TouchLayout.STICK] * h,
              sr = 1.35f * t.r[TouchLayout.STICK] * u;
        boolean free = true;
        for (int a = 0; a < 360; a += 5)
            free &= t.hit(sx + sr * (float) Math.cos(a), sy + sr * (float) Math.sin(a), w, h, false) < 0;
        check(free && sx + sr < w / 2f, "a thumb on the stick or beside it presses no button" + on);
        if (w * 9 >= h * 20) {
            float side = (w - h * 400 / 224f) / 2; // (what the 16:9 picture leaves at each side)
            check(t.x[3] * w + t.r[3] * u <= side && t.x[4] * w - t.r[4] * u >= w - side,
                "Start and Pause do not cover the 16:9 picture" + on);
        }
        // A thumb sliding from fire to jump, step by step
        int b = TouchLayout.FIRE, changes = 0;
        for (int i = 0; i <= 100; i++) {
            int n = t.slide(
                b, (t.x[0] + (t.x[1] - t.x[0]) * i / 100) * w, (t.y[0] + (t.y[1] - t.y[0]) * i / 100) * h, w, h);
            if (n != b)
                changes++;
            b = n;
        }
        check(b == TouchLayout.JUMP && changes == 1, "sliding from fire to jump hands over once" + on);
        check(t.slide(TouchLayout.FIRE, 0.5f * w, 0.4f * h, w, h) == TouchLayout.FIRE,
            "sliding off into the picture keeps the button" + on);
        check(t.slide(TouchLayout.START, t.x[0] * w, t.y[0] * h, w, h) == TouchLayout.START,
            "Start is never slid from" + on);
    }

    static String name(int d) {
        return ((d & 1) != 0 ? "U" : "") + ((d & 2) != 0 ? "D" : "") + ((d & 4) != 0 ? "L" : "")
            + ((d & 8) != 0 ? "R" : "");
    }

    static void stick() {
        float u = 1080, r = 0.17f * u, x = 324, y = 756;
        String[] want = {"R", "UR", "U", "UL", "L", "DL", "D", "DR"};
        boolean all = true;
        for (int i = 0; i < 8; i++) {
            TouchStick s = new TouchStick();
            double a = i * Math.PI / 4;
            s.press(x + 0.7f * r * (float) Math.cos(a), y - 0.7f * r * (float) Math.sin(a), x, y, r, u);
            all &= name(s.directions).equals(want[i]);
        }
        check(all, "a touch on the stick's edge gives its direction at once, all eight");
        TouchStick s = new TouchStick();
        s.press(x + 5, y - 5, x, y, r, u);
        check(s.directions == 0, "a touch in its middle gives none");
        s.press(x + 700, y - 300, x, y, r, u);
        check(s.directions == 0 && s.x == x + 700, "far from it the stick comes to the finger");
        s.press(x, y, x, y, r, u);
        s.drag(x + 100, y + 45, u);
        check(name(s.directions).equals("R"), "a thumb that sinks a little while running keeps running");
        s.press(x, y, x, y, r, u);
        s.drag(x + 100, y + 90, u);
        check(name(s.directions).equals("DR"), "and crawls when it means to");
        s.press(x, y, x, y, r, u);
        s.drag(x + 600, y, u);
        check(name(s.directions).equals("R") && Math.abs(s.x - (x + 600 - 0.12f * u)) < 1,
            "the stick follows a thumb that goes far");
        s.drag(x + 600 - 0.17f * u, y, u);
        check(name(s.directions).equals("L"), "so turning back takes a short way");
        s.release();
        check(s.directions == 0, "letting go gives none");
    }

    static void settings() {
        TouchLayout t = new TouchLayout();
        t.six = t.xx = t.slug = true;
        t.tools = 15;
        int w = 2400, h = 1080;
        t.move(0, -500, 99999, w, h);
        float r = t.r[0] * Math.min(w, h), before = t.r[1];
        check(Math.abs(t.x[0] * w - r) < 1 && Math.abs(t.y[0] * h - (h - r)) < 1,
            "a button dragged off the screen stays whole on it");
        t.scale(1, 1.12f);
        check(Math.abs(t.r[1] - before * 1.12f) < 1e-5 && t.r[2] == new TouchLayout().r[2],
            "one chosen button grows alone");
        for (int i = 0; i < 50; i++)
            t.scale(-1, 1.12f);
        boolean ok = true;
        for (float x : t.r)
            ok &= x <= TouchLayout.MAX_R + 1e-6;
        for (int i = 0; i < 50; i++)
            t.scale(-1, 1 / 1.12f);
        for (float x : t.r)
            ok &= x >= TouchLayout.MIN_R - 1e-6;
        check(ok, "sizes stay between the floor and the cap");
        for (int i = 0; i < 20; i++)
            t.opacity(-0.1f);
        check(Math.abs(t.alpha - 0.1f) < 1e-5, "opacity stops at 10 %");
        t.vibrate = t.autoFire = false;
        t.move(TouchLayout.STICK, 700, 500, w, h);
        TouchLayout back = TouchLayout.load(t.save());
        boolean same = Math.abs(back.alpha - t.alpha) < 1e-3 && !back.vibrate && !back.autoFire && !back.fresh;
        for (int i = 0; i < TouchLayout.COUNT; i++)
            same &= Math.abs(back.x[i] - t.x[i]) < 1e-3 && Math.abs(back.y[i] - t.y[i]) < 1e-3
                && Math.abs(back.r[i] - t.r[i]) < 1e-3;
        check(same, "save then load gives the same layout");
        TouchLayout def = new TouchLayout();
        // Version 0.17's line, without the change of weapon: every button stays where the player put it
        TouchLayout kept = TouchLayout.load("2 0.9 0.8 0.13 0.8 0.85 0.11 0.85 0.5 0.1 0.05 0.2 0.07 0.95 0.1 0.06"
            + " 0.2 0.7 0.17 0.450 1 1");
        check(kept.x[TouchLayout.STICK] == 0.2f && kept.y[TouchLayout.STICK] == 0.7f && kept.x[0] == 0.9f
                && kept.x[TouchLayout.WEAPON] == def.x[TouchLayout.WEAPON] && !kept.fresh,
            "a line from before the weapon button keeps its places");
        TouchLayout next = TouchLayout.load("3 0.9 0.8 0.13 0.8 0.85 0.11 0.85 0.5 0.1 0.05 0.2 0.07 0.95 0.1 0.06"
            + " 0.7 0.6 0.08 0.2 0.7 0.17 0.450 1 1");
        check(next.x[TouchLayout.STICK] == 0.2f && next.x[TouchLayout.WEAPON] == 0.7f
                && next.x[TouchLayout.SPECIAL] == def.x[TouchLayout.SPECIAL] && !next.fresh,
            "a line from before the special attack keeps its places");
        check(def.hit(def.x[TouchLayout.WEAPON] * 2400, def.y[TouchLayout.WEAPON] * 1080, 2400, 1080, true)
                != TouchLayout.WEAPON, "the weapon button is not there in the other games");
        TouchLayout last = TouchLayout.load("4 0.9 0.8 0.13 0.8 0.85 0.11 0.85 0.5 0.1 0.05 0.2 0.07 0.95 0.1 0.06"
            + " 0.7 0.6 0.08 0.75 0.4 0.08 0.2 0.7 0.17 0.450 1 1");
        check(last.x[TouchLayout.STICK] == 0.2f && last.x[TouchLayout.SPECIAL] == 0.75f
                && last.x[TouchLayout.REWIND] == def.x[TouchLayout.REWIND] && !last.fresh,
            "a line from before the training tools keeps its places");
        String shown = "";
        for (int on : new int[] {1, 2, 4, 8}) {
            last.tools = on;
            for (int i = 0; i < TouchLayout.COUNT; i++)
                shown += last.has(i) && i > TouchLayout.SPECIAL && i < TouchLayout.STICK ? NAMES[i] + " " : "";
            shown += "/";
        }
        TouchLayout five = TouchLayout.load("5" + " 0.6 0.6 0.07".repeat(13) + " 0.2 0.7 0.17 0.450 1 1");
        check(five.x[TouchLayout.STICK] == 0.2f && five.x[TouchLayout.GO_ON] == 0.6f
                && five.x[TouchLayout.ACTION] == def.x[TouchLayout.ACTION] && !five.fresh,
            "a line from before Metal Slug XX's buttons keeps its places");
        five.xx = true;
        check(five.has(TouchLayout.SPECIAL) && five.has(TouchLayout.MELEE) && !five.has(TouchLayout.SLUG),
            "Call the Slug has a button only while the cheat is on");
        check(shown.equals("REWIND /SET BACK /FAST /STEP RESUME /"), "each tool shows its own buttons: " + shown);
        String old = "1"
            + " 0.5 0.5 0.1".repeat(7) + " 0.450 0.1600 1"; // (version 0.10's, with A B C D Coin Start Menu)
        for (String bad : new String[] {null, "", "2 1 2 3", "2 a b c", old}) {
            TouchLayout l = TouchLayout.load(bad);
            check(l.x[0] == def.x[0] && l.r[5] == def.r[5] && l.fresh,
                "an older or broken saved line gives the default: " + bad);
        }
    }

    public static void main(String[] args) {
        if (args.length == 2) { // (the default places on a screen, for a picture of them)
            TouchLayout t = new TouchLayout();
        t.six = t.xx = t.slug = true;
            t.fit(Integer.parseInt(args[0]), Integer.parseInt(args[1]));
            for (int i = 0; i < TouchLayout.COUNT; i++)
                System.out.println(NAMES[i] + " " + t.x[i] + " " + t.y[i] + " " + t.r[i]);
            return;
        }
        for (int[] s : new int[][] {{2400, 1080}, {3200, 1440}, {1920, 1080}, {2560, 1600}, {1600, 720}})
            screen(s[0], s[1]);
        stick();
        settings();
        System.out.println(failed == 0 ? "all passed" : failed + " FAILED");
        System.exit(failed == 0 ? 0 : 1);
    }
}
