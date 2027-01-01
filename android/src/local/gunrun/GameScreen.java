// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: what the two game activities share (GameActivity for SDL 2, Game3Activity for SDL 3).
package local.gunrun;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Process;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Display;
import android.view.PixelCopy;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.DateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

final class GameScreen {
    // For a game that is started again (Setup): how the last one ended, and whether to load the player's place
    static final String START = "start", LOAD = "load";
    private static final int PICTURE_EVERY = 15000; // ms
    private static final int PICTURE_WIDTH = 640;

    static Games.Game chosen(Activity activity) {
        try {
            byte[] id = Files.readAllBytes(LauncherActivity.chosenFile(activity).toPath());
            Games.Game game = Games.byId(new String(id, StandardCharsets.UTF_8).trim());
            if (game != null)
                return game;
        } catch (IOException e) {
            Log.e("GunRun", "chosen.txt", e);
        }
        return Games.ALL[0];
    }

    static void variable(String name, String value) {
        try {
            if (value.isEmpty())
                Os.unsetenv(name);
            else
                Os.setenv(name, value, true);
        } catch (ErrnoException e) {
            Log.e("GunRun", name, e);
        }
    }

    // What the PC's launcher tells the game about its settings, and how it is started
    static Setup prepare(Activity activity, File home, String game) throws IOException {
        Setup setup = new Setup(home, game);
        if (setup.noConsole())
            Toast.makeText(activity, R.string.no_console, Toast.LENGTH_LONG).show();
        int start = activity.getIntent().getIntExtra(START, 0);
        boolean load = activity.getIntent().getBooleanExtra(LOAD, false);
        for (Map.Entry<String, String> one : setup.variables(start, load).entrySet())
            variable(one.getKey(), one.getValue());
        useLanguage(activity);
        return setup;
    }

    // On the game's own thread, before it starts. Android took the app away in the middle of a game, and ended it: on from
    // there, if the player wants to (again: Android itself starts the game once more, as if it had never been away)
    static void goOn(Activity activity, File left, boolean again) {
        boolean[] yes = {again};
        if (left == null || !again && activity.getIntent().getIntExtra(START, 0) != 0)
            return;
        CountDownLatch answered = new CountDownLatch(again ? 0 : 1);
        if (!again)
            activity.runOnUiThread(()
                -> new AlertDialog.Builder(activity)
                       .setTitle(R.string.go_on)
                       .setMessage(when(left))
                       .setPositiveButton(R.string.go_on_yes, (dialog, which) -> yes[0] = true)
                       .setNegativeButton(R.string.go_on_no, null)
                       .setOnDismissListener(dialog -> answered.countDown())
                       .show());
        try {
            while (!answered.await(100, TimeUnit.MILLISECONDS) && !activity.isDestroyed())
                ;
        } catch (InterruptedException e) {
            return;
        }
        if (!yes[0])
            return;
        variable("SLUG_LOAD", "100");
        variable("SLUG_START", "");
    }

    static String when(File file) {
        return DateFormat.getDateTimeInstance(DateFormat.SHORT, DateFormat.SHORT).format(new Date(file.lastModified()));
    }

    // The menu is in the app's language or the phone's, where there is a table for it
    static void useLanguage(Activity activity) {
        Media.start(activity, LauncherActivity.gamesFolder(activity));
        variable("SLUG_PHONE", "1");
        variable("SLUG_HDR", hdr(activity) ? "1" : "");
        String language = Look.language(activity);
        variable("RECOMP_LANGUAGE", language.isEmpty() ? Locale.getDefault().toLanguageTag() : language);
    }

    // Whether the phone's screen takes HDR10, for the row HDR here and in the game's menu
    static boolean hdr(Context context) {
        Display screen = context.getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
        Display.HdrCapabilities can = screen == null ? null : screen.getHdrCapabilities();
        for (int type : can == null ? new int[0] : can.getSupportedHdrTypes())
            if (type == Display.HdrCapabilities.HDR_TYPE_HDR10)
                return true;
        return false;
    }

    static GameMenu addControls(Activity activity, ViewGroup layout, TouchPad.Keys keys) {
        int all = ViewGroup.LayoutParams.MATCH_PARENT;
        Games.Game game = chosen(activity);
        TouchPad pad = new TouchPad(activity, keys, game.id.equals("mslug6"), Games.xx(game));
        layout.addView(pad, new ViewGroup.LayoutParams(all, all));
        for (int i = 0; i < layout.getChildCount(); i++)
            if (layout.getChildAt(i) instanceof SurfaceView)
                takePictures(activity, (SurfaceView) layout.getChildAt(i));
        return new GameMenu(pad, keys);
    }

    static File picture(File games, Games.Game game) {
        return new File(Games.home(games, game), "picture.jpg");
    }

    // For the first screen: what the game shows, without the touch controls, every now and then. The last one stays
    private static void takePictures(Activity activity, SurfaceView screen) {
        File file = picture(LauncherActivity.gamesFolder(activity), chosen(activity));
        HandlerThread thread = new HandlerThread("pictures", Process.THREAD_PRIORITY_BACKGROUND);
        thread.start();
        Handler writes = new Handler(thread.getLooper());
        screen.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (activity.isDestroyed())
                    return;
                if (screen.hasWindowFocus() && screen.getHolder().getSurface().isValid())
                    takePicture(screen, file, writes);
                screen.postDelayed(this, PICTURE_EVERY);
            }
        }, PICTURE_EVERY);
    }

    private static void takePicture(SurfaceView screen, File file, Handler writes) {
        Rect from = Pictures.middle(screen.getHolder().getSurfaceFrame());
        Bitmap picture = Bitmap.createBitmap(PICTURE_WIDTH, PICTURE_WIDTH * 9 / 16, Bitmap.Config.ARGB_8888);
        try {
            PixelCopy.request(screen, from, picture, result -> {
                if (result == PixelCopy.SUCCESS && Pictures.worthKeeping(picture))
                    Pictures.write(picture, file);
            }, writes);
        } catch (IllegalArgumentException e) { // The surface went away meanwhile
            Log.w("GunRun", "picture", e);
        }
    }

    static void hideBars(Activity activity) {
        if (Build.VERSION.SDK_INT < 30) { // Android 10
            activity.getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
            return;
        }
        WindowInsetsController bars = activity.getWindow().getInsetsController();
        if (bars == null)
            return;
        bars.hide(WindowInsets.Type.systemBars());
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    }
}
