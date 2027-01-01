// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: Metal Slug 6, on the core of ms6 with the PC's own player and menu. It uses SDL 3, as
// Game3Activity does. The core reads mslug6.zip: it is made here, once, from the player's files. The pause button and
// Android's Back open the game's menu.
package local.gunrun;

import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;
import android.view.KeyEvent;
import android.widget.Toast;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import org.libsdl3.app.SDLActivity;

public class Game6Activity extends SDLActivity {
    private static final int LOAD = 10; // What ask() takes: the game as it was left (phone6.cpp)
    private File home, saves;
    private Setup setup;
    private GameMenu menu;

    private static native void ask(int what);

    @Override
    protected void onCreate(Bundle saved) {
        home = Games.home(LauncherActivity.gamesFolder(this), GameScreen.chosen(this));
        GameScreen.variable("RECOMP_LOG", Game3Activity.log(home).getPath());
        saves = save();
        try {
            setup = GameScreen.prepare(this, home, "mslug6");
            saves = setup.saves();
        } catch (IOException e) {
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
        if (!new File(save(), "ms6_boot.state").exists())
            Toast.makeText(this, R.string.first_start, Toast.LENGTH_LONG).show();
        else if (!again() && getIntent().getIntExtra(GameScreen.START, 0) == 0 && place().exists())
            new AlertDialog.Builder(this)
                .setTitle(R.string.go_on)
                .setMessage(GameScreen.when(place()))
                .setPositiveButton(R.string.go_on_yes, (dialog, which) -> ask(LOAD))
                .setNegativeButton(R.string.go_on_no, null)
                .show();
    }

    // Started again by the game itself (screen shape, play area): it goes on where it was, without a question
    private boolean again() {
        return getIntent().getBooleanExtra(GameScreen.LOAD, false);
    }

    // The place kept when the app was left
    private File place() {
        return new File(saves, "mslug6-0.slot");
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

    private File save() {
        return new File(home, "saves");
    }

    private File zip() {
        return new File(home, "mslug6.zip");
    }

    // Not compressed: the files hardly get smaller
    static void pack(File from, String[] files, File zip) throws IOException {
        File part = new File(zip.getPath() + ".part");
        try (ZipOutputStream out = new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(part), 1 << 16))) {
            out.setMethod(ZipOutputStream.STORED);
            for (int i = 0; i < files.length; i += 2) {
                File file = new File(from, files[i]);
                ZipEntry entry = new ZipEntry(files[i]);
                entry.setSize(file.length());
                entry.setCompressedSize(file.length());
                entry.setCrc(Long.parseLong(files[i + 1], 16));
                out.putNextEntry(entry);
                Files.copy(file.toPath(), out);
                out.closeEntry();
            }
        }
        if (!part.renameTo(zip))
            throw new IOException("cannot write " + zip);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        Media.keep(this, LauncherActivity.gamesFolder(this));
        // Not System.exit: it would take the core apart while its threads may still run
        Process.killProcess(Process.myPid());
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus)
            GameScreen.hideBars(this);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "mslug6"};
    }

    @Override
    protected String[] getArguments() {
        String[] usual = {"--roms", home.getPath(), "--save", save().getPath()};
        String load = System.getenv("SLUG_LOAD"); // (a save from the first screen, or the place of the last start)
        if (load == null || load.isEmpty())
            return usual;
        String[] all = Arrays.copyOf(usual, usual.length + 2);
        all[usual.length] = "--load";
        all[usual.length + 1] = load;
        return all;
    }

    // On SDL's own thread, so the screen goes on while the zip is written
    @Override
    protected void main() {
        save().mkdirs();
        try {
            if (!zip().exists()) {
                Games.Game game = Games.byId("mslug6");
                pack(Games.roms(LauncherActivity.gamesFolder(this), game), game.files, zip());
            }
        } catch (IOException e) {
            Log.e("GunRun", "mslug6.zip", e);
            LauncherActivity.leaveNote(this, "mslug6.zip: " + e);
            return;
        }
        int code = SDLActivity.nativeRunMain(getMainSharedObject(), getMainFunction(), getArguments());
        if (code != 0 && !Setup.startsAgain(code))
            LauncherActivity.leaveNote(this, "main: " + code);
        try {
            if (setup != null)
                Setup.leaveAgain(home, "mslug6", code, setup.language());
        } catch (IOException e) {
            Log.e("GunRun", "again", e);
        }
    }
}
