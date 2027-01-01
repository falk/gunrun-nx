// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: Metal Slug 3, 4 and 5, on the engine of games345. It uses SDL 3, whose Java classes have the
// same names as SDL 2's: this SDL 3 is built with its own package, org.libsdl3.app (docs/BUILDING.md). The game
// gets what the PC launcher gives it (launcher/slug/go.cpp).
package local.gunrun;

import android.media.AudioManager;
import android.content.Intent;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.KeyEvent;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.libsdl3.app.SDLActivity;

public class Game3Activity extends SDLActivity {
    // The touch controls send 3 for the coin and 1 for Start, as in the other games. The engine's own are off.
    private static final String FIRST_SETTINGS = "[keyboard1]\nstart=1\ncoin=3\n\n[features]\ntouch_controls=1\n";
    private Games.Game game;
    private File home;
    private Setup setup;
    private File left;
    private boolean again; // Android starts it once more, after it ended it itself
    private GameMenu menu;

    @Override
    protected void onCreate(Bundle saved) {
        game = GameScreen.chosen(this);
        home = Games.home(LauncherActivity.gamesFolder(this), game);
        try {
            prepare();
            setup = GameScreen.prepare(this, home, game.id);
            left = setup.left();
            again = saved != null;
        } catch (IOException | ErrnoException e) {
            Log.e("GunRun", "prepare", e);
        }
        GameScreen.variable("RECOMP_FOLDER", home.getPath());
        GameScreen.variable("RECOMP_LOG", log(home).getPath());
        AudioManager audio = getSystemService(AudioManager.class);
        String frames = audio.getProperty(AudioManager.PROPERTY_OUTPUT_FRAMES_PER_BUFFER);
        String rate = audio.getProperty(AudioManager.PROPERTY_OUTPUT_SAMPLE_RATE);
        GameScreen.variable("RECOMP_AUDIO_BURST", frames == null ? "" : frames);
        GameScreen.variable("RECOMP_AUDIO_RATE", rate == null ? "" : rate);
        super.onCreate(saved);
        menu = GameScreen.addControls(this, mLayout, (code, down) -> {
            if (down)
                SDLActivity.onNativeKeyDown(code);
            else
                SDLActivity.onNativeKeyUp(code);
        });
        GameScreen.hideBars(this);
    }

    static File log(File home) {
        return new File(home, "game.log");
    }

    private File sets() {
        return new File(home, "sets");
    }

    private File settings() {
        return new File(home, "settings.ini");
    }

    // The engine reads a folder with one folder for each set
    private void prepare() throws IOException, ErrnoException {
        File games = LauncherActivity.gamesFolder(this);
        sets().mkdirs();
        link(Games.roms(games, game), new File(sets(), game.id));
        link(Games.bios(games), new File(sets(), "neogeo"));
        if (!settings().exists())
            Files.write(settings().toPath(), FIRST_SETTINGS.getBytes(StandardCharsets.UTF_8));
    }

    private static void link(File from, File to) throws ErrnoException {
        if (!to.exists()) {
            to.delete(); // A link to a folder that is gone
            Os.symlink(from.getPath(), to.getPath());
        }
    }

    @Override
    protected boolean onUnhandledMessage(int command, Object value) {
        return menu != null && menu.told(command, value);
    }

    @Override
    protected void onActivityResult(int question, int how, Intent answer) {
        super.onActivityResult(question, how, answer);
        Media.answered(this, LauncherActivity.gamesFolder(this), question, answer);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        return menu != null && menu.back(event) || super.dispatchKeyEvent(event);
    }

    @Override
    protected void onStart() {
        super.onStart();
        Setup.away(home, false);
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (!isFinishing())
            Setup.away(home, true);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        Media.keep(this, LauncherActivity.gamesFolder(this));
        System.exit(0);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus)
            GameScreen.hideBars(this);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", game.id};
    }

    @Override
    protected String[] getArguments() {
        GameScreen.goOn(this, left, again);
        File saves = new File(home, "saves");
        try {
            if (setup != null)
                saves = setup.saves();
        } catch (IOException e) {
            Log.e("GunRun", "saves", e);
        }
        String speed = setup == null || setup.fast() ? "2" : "1";
        return new String[] {"--roms", sets().getPath(), "--cpu-speed", speed, "--settings", settings().getPath(),
            "--saves", saves.getPath(), "--software"};
    }

    // As SDL's, but a game that ends with an error leaves a note for the first screen
    @Override
    protected void main() {
        int code = SDLActivity.nativeRunMain(getMainSharedObject(), getMainFunction(), getArguments());
        if (code != 0 && !Setup.startsAgain(code))
            LauncherActivity.leaveNote(this, "main: " + code);
        try {
            if (setup != null)
                Setup.leaveAgain(home, game.id, code, setup.language());
        } catch (IOException e) {
            Log.e("GunRun", "settings", e);
        }
    }
}
