// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: Metal Slug XX (msxx/), the Xbox 360 game. It uses SDL 3 for its window, sound and gamepads, and Vulkan
// for the picture. Its own folder is saves: options.txt, the scores and the console's saves, as on the PC. The pause button and
// Android's Back open the game's menu.
package local.gunrun;

import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;
import android.view.KeyEvent;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

import org.libsdl3.app.SDLActivity;

public class GameXXActivity extends SDLActivity {
    private static final int ENDS = GameMenu.MESSAGE + 1; // From the game (window_sdl.cpp): everything is saved
    private File home;
    private GameMenu menu;
    private String how = ""; // How this start plays: attack, speedrun, bossrush, bossrush3 ..., begin, 2 4 (a mission and its part) or nothing

    @Override
    protected void onCreate(Bundle saved) {
        home = XxFiles.home(this);
        saves().mkdirs();
        Game3Activity.log(home).delete();
        how = how();
        GameScreen.variable("RECOMP_LOG", Game3Activity.log(home).getPath());
        GameScreen.variable("MSXX_HOME", saves().getPath());
        GameScreen.variable("HOME", saves().getPath());
        GameScreen.variable("XDG_DATA_HOME", saves().getPath());
        GameScreen.variable("MSXX_SETTINGS", Setup.settings(home).getPath()); // (the custom soundtrack is beside it)
        GameScreen.variable("SLUG_ATTACK_TABLE", new File(saves(), "score_attack.txt").getPath());
        GameScreen.variable("MSXX_AGAIN_FILE", word().getPath());
        GameScreen.variable("GUNRUN_AGAIN", Setup.again(home).getPath());
        GameScreen.variable("GUNRUN_NOTE", LauncherActivity.noteFile(this).getPath());
        GameScreen.useLanguage(this);
        super.onCreate(saved);
        menu = GameScreen.addControls(this, mLayout, (code, down) -> {
            if (down)
                SDLActivity.onNativeKeyDown(code);
            else
                SDLActivity.onNativeKeyUp(code);
        });
        menu.pad.callsSlug(callsSlug());
        GameScreen.hideBars(this);
    }

    private File saves() {
        return new File(home, "saves");
    }

    // The game's own word for how it wants to be started again
    private File word() {
        return new File(home, "again-how.txt");
    }

    private String how() {
        int start = getIntent().getIntExtra(GameScreen.START, 0);
        String word = "";
        try {
            if (start != 0 && word().isFile())
                word = new String(Files.readAllBytes(word().toPath()), StandardCharsets.UTF_8).trim();
        } catch (IOException e) {
            Log.e("GunRun", "again", e);
        }
        word().delete();
        if (word.matches("attack|speedrun|begin|bossrush\\d?"))
            return word;
        if (start >= Setup.MISSION && start < Setup.SLOT)
            return (start - Setup.MISSION) / 100 + " " + start % 100;
        if (start >= Setup.BOSS_RUSH && start <= Setup.LAST_BOSS)
            return "bossrush" + (start == Setup.BOSS_RUSH ? "" : start - Setup.BOSS_RUSH);
        return start == Setup.ATTACK ? "attack" : start == Setup.SPEEDRUN ? "speedrun" : "";
    }

    private Map<String, String> options() {
        Map<String, String> all = new TreeMap<>();
        File file = new File(saves(), "options.txt");
        try {
            if (file.isFile())
                for (String line : Files.readAllLines(file.toPath(), StandardCharsets.UTF_8)) {
                    int equals = line.indexOf('=');
                    if (equals > 0)
                        all.put(line.substring(0, equals).trim(), line.substring(equals + 1).trim());
                }
        } catch (IOException e) {
            Log.e("GunRun", "options.txt", e);
        }
        return all;
    }

    // Cheats > Call the Slug: only then there is a button for it
    private boolean callsSlug() {
        return "true".equals(options().get("call_vehicle"));
    }

    @Override
    protected boolean onUnhandledMessage(int command, Object value) {
        if (command == ENDS) {
            finish();
            return true;
        }
        if (menu == null)
            return false;
        menu.pad.callsSlug(callsSlug());
        return menu.told(command, value);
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
    protected void onDestroy() {
        super.onDestroy();
        Media.keep(this, LauncherActivity.gamesFolder(this));
        // Not System.exit: it would take the game apart while its threads still run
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
        return new String[] {"c++_shared", "SDL3", "rexruntime", "mslugxx"};
    }

    // As the PC's launcher starts it (launcher/slug/goxx.h)
    @Override
    protected String[] getArguments() {
        List<String> all = new ArrayList<>();
        all.add("--game_data_root=" + new File(home, "game").getPath());
        all.add("--log_file=" + Game3Activity.log(home).getPath());
        if (how.equals("attack"))
            all.add("--score_attack=true");
        else if (how.equals("speedrun"))
            all.add("--speedrun=true");
        else if (how.equals("begin"))
            all.add("--to_select=true");
        else if (how.startsWith("bossrush")) {
            all.add("--boss_rush=true");
            if (how.length() > 8)
                all.add("--boss_rush_mission=" + how.substring(8));
        } else if (!how.isEmpty()) {
            all.add("--start_mission=" + how.substring(0, 1));
            all.add("--start_area=" + how.substring(2));
            all.add("--to_select=true");
        }
        // 4:3: the picture the game has for a 4:3 television, with sharp menus
        if ("false".equals(options().get("widescreen"))) {
            all.add("--video_mode_width=640");
            all.add("--video_mode_height=480");
            all.add("--resolution_scale=2");
        }
        return all.toArray(new String[0]);
    }

    // On SDL's own thread, so the screen goes on meanwhile
    @Override
    protected void main() {
        try {
            String wrong = XxFiles.prepare(this);
            if (!wrong.isEmpty()) {
                LauncherActivity.leaveNote(this, wrong);
                return;
            }
            XxFiles.settings(this, true);
        } catch (IOException e) {
            Log.e("GunRun", "prepare", e);
            LauncherActivity.leaveNote(this, "Metal Slug XX: " + e);
            return;
        }
        // It only comes back when it could not start, and has left its own words then (android_util.cpp)
        int code = SDLActivity.nativeRunMain(getMainSharedObject(), getMainFunction(), getArguments());
        if (code != 0 && !LauncherActivity.noteFile(this).isFile())
            LauncherActivity.leaveNote(this, "main: " + code);
    }
}
