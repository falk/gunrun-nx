// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: Metal Slug 1, 2 and X. SDL 2's activity loads libSDL2.so and the game's own library, lib<id>.so
// (games12/build.py, SLUG_TARGET=android), and calls its main with the folders of the player's files. The saves and
// player.ini go into the app's own storage (SLUG_HOME, SLUG_SETTINGS). Over SDL's surface: the touch controls.
package local.gunrun;

import android.content.Intent;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.KeyEvent;

import java.io.File;
import java.io.IOException;

import org.libsdl.app.SDLActivity;

public class GameActivity extends SDLActivity {
    private static final int ENDS = GameMenu.MESSAGE + 1; // From the game, with the code its main ends with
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
        home.mkdirs();
        GameScreen.variable("SLUG_SETTINGS", new File(home, "player.ini").getPath());
        try {
            Setup.takeOldSettings(home, game.id.equals("mslug"));
            setup = GameScreen.prepare(this, home, game.id);
            left = setup.left();
            again = saved != null;
            share();
        } catch (IOException | ErrnoException e) {
            Log.e("GunRun", "prepare", e);
        }
        super.onCreate(saved);
        menu = GameScreen.addControls(this, mLayout, (code, down) -> {
            if (down)
                SDLActivity.onNativeKeyDown(code);
            else
                SDLActivity.onNativeKeyUp(code);
        });
        GameScreen.hideBars(this);
    }

    // 2 Turbo reads one folder: Metal Slug 2's files are linked into it
    private void share() throws IOException, ErrnoException {
        File games = LauncherActivity.gamesFolder(this), folder = Games.roms(games, game);
        folder.mkdirs();
        for (int i = 0; i < game.files.length; i += 2) {
            File from = Games.path(games, game, i), to = new File(folder, game.files[i]);
            if (from.equals(to) || to.exists())
                continue;
            to.delete(); // A link to a file that is gone
            Os.symlink(from.getPath(), to.getPath());
        }
    }

    @Override
    protected boolean onUnhandledMessage(int command, Object value) {
        if (command != ENDS)
            return menu != null && menu.told(command, value);
        try {
            if (setup != null)
                Setup.leaveAgain(home, game.id, (Integer) value, setup.language());
        } catch (IOException e) {
            Log.e("GunRun", "again", e);
        }
        return true;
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

    // The process ends with the game: the library's variables would otherwise still hold it when the next one starts
    @Override
    protected void onDestroy() {
        super.onDestroy(); // (waits for the game's own end, which writes its saves)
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
        return new String[] {"SDL2", game.id};
    }

    // window.c has SDL_MAIN_HANDLED: the game's own main
    @Override
    protected String getMainFunction() {
        return "main";
    }

    @Override
    protected String[] getArguments() {
        GameScreen.goOn(this, left, again);
        File games = LauncherActivity.gamesFolder(this);
        return new String[] {
            "--rom-path", Games.roms(games, game).getPath(), "--bios-path", Games.bios(games).getPath()};
    }
}
