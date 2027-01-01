// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the first screen. The player picks their own sets once (neogeo.zip and each game's); the files
// the games read are unpacked into the app's own storage (RomImport), where the game reads them as the PC launcher's
// go.cpp has it read its folder (--rom-path). It looks like the PC launcher's Library: a tall strip for each game
// (GameSlot), and beside them what to do with the one picked.
package local.gunrun;

import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.text.SpannableString;
import android.text.format.DateUtils;
import android.text.style.ForegroundColorSpan;
import android.view.Gravity;
import android.view.View;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

public class LauncherActivity extends Look {
    private static final int PICK = 1, WAY = 2, SETTINGS = 3, SAVES = 4;
    private static final int[] COLORS = {Color.rgb(176, 74, 36), Color.rgb(196, 138, 34), Color.rgb(140, 44, 52),
        Color.rgb(48, 112, 84), Color.rgb(52, 92, 140), Color.rgb(104, 76, 136), Color.rgb(98, 118, 44),
        Color.rgb(44, 108, 122)};
    private List<Games.Game> games; // A strip each
    private final List<GameSlot> slots = new ArrayList<>();
    private Games.Game picked;
    private PlateButton play, last, version, settings;
    private final List<PlateButton> ways = new ArrayList<>();
    private TextView status, state, saved;
    private Saves.Save newest;
    private int reached; // Metal Slug XX saves by itself: the mission to go on at
    private View title, logRow;
    private Thread logging; // Writes the last start's log
    private ProgressBar working;
    private boolean busy;
    private String shownIn; // The app's language

    static File gamesFolder(Context c) {
        return new File(c.getFilesDir(), "games");
    }
    // The game GameActivity runs, by its id. A file and not the intent: Android may bring the activity back with an
    // older one.
    static File chosenFile(Context c) {
        return new File(gamesFolder(c), "chosen.txt");
    }

    // The games whose library this APK has (assets/games.txt, tools/android_apk.py)
    private static List<Games.Game> packed(Context c) {
        List<Games.Game> all = new ArrayList<>();
        try (BufferedReader r =
                 new BufferedReader(new InputStreamReader(c.getAssets().open("games.txt"), StandardCharsets.UTF_8))) {
            for (String l; (l = r.readLine()) != null;) {
                Games.Game g = Games.byId(l.trim());
                if (g != null)
                    all.add(g);
            }
        } catch (IOException e) {
            android.util.Log.e("GunRun", "games.txt", e);
        }
        return all;
    }

    // 2 and 2 Turbo are one card
    static List<Games.Game> cards(Context c) {
        List<Games.Game> all = packed(c);
        if (all.contains(Games.byId("mslug2")))
            all.remove(Games.byId("mslug2t"));
        return all;
    }

    // Both versions of 2 can be played
    private static boolean versions(Context c, Games.Game g) {
        Games.Game turbo = Games.byId("mslug2t");
        File games = gamesFolder(c);
        return g != null && g.id.equals("mslug2") && packed(c).contains(turbo) && ready(games, turbo) && ready(games, g);
    }

    // The version to play: Turbo unless the player chose the other
    static Games.Game version(Context c, Games.Game g) {
        boolean turbo = c.getSharedPreferences("app", MODE_PRIVATE).getBoolean("turbo", true);
        return turbo && versions(c, g) ? Games.byId("mslug2t") : g;
    }

    static void version(Context c, boolean turbo) {
        c.getSharedPreferences("app", MODE_PRIVATE).edit().putBoolean("turbo", turbo).apply();
    }

    private Games.Game version(Games.Game g) {
        return version(this, g);
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        shownIn = language(this);
        games = cards(this);
        build();
    }

    // Turned, resized or beside another app: the same screen with as many columns as suit it
    @Override
    public void onConfigurationChanged(Configuration now) {
        super.onConfigurationChanged(now);
        CharSequence message = status.getText();
        build();
        if (busy)
            status.setText(message);
        loadPictures();
    }

    private void build() {
        slots.clear();
        if (picked == null)
            picked = lastPlayed();
        Configuration screen = getResources().getConfiguration();
        boolean wide = wide();
        LinearLayout main = new LinearLayout(this);
        main.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        main.setPadding(dp(12), dp(8), dp(12), dp(8));
        int full = FULL, own = OWN;
        LinearLayout select = select(wide ? screen.screenWidthDp * 2 / 3 : screen.screenWidthDp);
        main.addView(select, new LinearLayout.LayoutParams(wide ? 0 : full, wide ? full : 0, 1));
        int across = dp(Math.max(270, Math.min(400, screen.screenWidthDp * 3 / 10)));
        LinearLayout.LayoutParams beside = new LinearLayout.LayoutParams(wide ? across : full, own);
        beside.gravity = Gravity.CENTER_VERTICAL;
        beside.setMargins(wide ? dp(14) : 0, wide ? 0 : dp(8), 0, 0);
        main.addView(panel(), beside);

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true); // The strips take the height there is; on a low screen they keep theirs
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout all = column();
        all.addView(main, new LinearLayout.LayoutParams(full, 0, 1));
        all.addView(logRow = logRow());
        scroll.addView(all);
        setScreen(header(screen.screenWidthDp >= 640), scroll);
        refresh();
        if (!games.isEmpty())
            slots.get(games.indexOf(picked)).requestFocus(); // (for a gamepad: a finger leaves nothing in focus)
    }

    // There once a game was started
    private View logRow() {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), 0, dp(12), dp(8));
        TextView what = words(12, Arcade.QUIET, getString(R.string.log_words));
        what.setPadding(0, 0, dp(12), 0);
        row.addView(what, new LinearLayout.LayoutParams(0, OWN, 1));
        row.addView(button(false, R.string.log_share, v -> shareLog()));
        row.setVisibility(LastLog.file(this).isFile() ? View.VISIBLE : View.GONE);
        return row;
    }

    private void writeLog(String ended) {
        logging = new Thread(() -> {
            try {
                LastLog.write(this, ended);
                runOnUiThread(() -> logRow.setVisibility(View.VISIBLE));
            } catch (IOException | RuntimeException e) {
                android.util.Log.e("GunRun", "last-log.txt", e);
            }
        });
        logging.start();
    }

    // Through Android's own list of apps: the player picks where it goes, and sees the text there first
    private void shareLog() {
        Thread before = logging;
        new Thread(() -> {
            try {
                if (before != null)
                    before.join();
                Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("text/plain");
                send.putExtra(Intent.EXTRA_SUBJECT, "GunRun log");
                send.putExtra(Intent.EXTRA_TEXT,
                    new String(Files.readAllBytes(LastLog.file(this).toPath()), StandardCharsets.UTF_8));
                runOnUiThread(() -> startActivity(Intent.createChooser(send, getString(R.string.log_share))));
            } catch (IOException | InterruptedException e) {
                android.util.Log.e("GunRun", "share", e);
            }
        }).start();
    }

    // roomy: all in one row with their full words; else the buttons are in a row of their own
    private LinearLayout header(boolean roomy) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(3), dp(12), dp(3));
        row.setBackgroundColor(Arcade.PANEL);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.logo);
        logo.setContentDescription("GunRun");
        row.addView(logo, new LinearLayout.LayoutParams(dp(90), dp(44)));
        working = new ProgressBar(this);
        LinearLayout.LayoutParams small = new LinearLayout.LayoutParams(dp(20), dp(20));
        small.setMargins(dp(12), 0, 0, 0);
        row.addView(working, small);
        status = words(13, Arcade.QUIET);
        status.setMaxLines(2);
        status.setPadding(dp(12), 0, dp(8), 0);
        row.addView(status, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        View[] buttons = {
            button(false, roomy ? R.string.global_settings : R.string.global_short, v -> settings(null)),
            button(false, R.string.saves, v -> {
                if (!busy)
                    startActivityForResult(new Intent(this, SavesActivity.class), SAVES);
            }),
            button(false, roomy ? R.string.add : R.string.add_short, v -> pick()),
            button(false, R.string.help, v -> tell(getString(R.string.help), getString(R.string.controls)
                + (games.contains(Games.byId("mslugxx")) ? "\n\n" + getString(R.string.controls_xx) : ""), false))};
        LinearLayout under = new LinearLayout(this);
        for (int i = 0; i < buttons.length; i++)
            (roomy ? row : under).addView(buttons[i], size(roomy ? OWN : 0, OWN, roomy ? 0 : 1, i == 0 ? 0 : 8, 0, 0, 0));
        if (roomy)
            return row;
        LinearLayout both = column();
        both.setBackgroundColor(Arcade.PANEL);
        both.addView(row);
        under.setPadding(dp(12), 0, dp(12), dp(5));
        both.addView(under);
        return both;
    }

    // The strips: in one row, or in two where they would be too narrow for a finger
    private LinearLayout select(int width) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int full = LinearLayout.LayoutParams.MATCH_PARENT;
        box.addView(arcade(() -> getString(R.string.choose), 3, true), new LinearLayout.LayoutParams(full, dp(30)));
        for (Games.Game g : games) {
            String sign = g.id.equals("mslug") ? "1" : g.id.substring("mslug".length()).toUpperCase(Locale.ROOT);
            GameSlot slot = new GameSlot(this, g.title, sign, COLORS[slots.size() % COLORS.length]);
            slot.setOnClickListener(v -> {
                if (picked == g)
                    choose(g, 0); // A second press on the one picked plays it
                else
                    pickGame(g);
            });
            slot.setOnFocusChangeListener((v, focus) -> {
                if (focus && picked != g)
                    pickGame(g);
            });
            slots.add(slot);
        }
        int columns = width / Math.max(1, slots.size()) >= 64 ? slots.size() : (slots.size() + 1) / 2;
        for (int from = 0; from < slots.size(); from += columns) {
            LinearLayout row = new LinearLayout(this);
            row.setGravity(Gravity.CENTER_HORIZONTAL);
            row.setWeightSum(columns);
            for (int i = from; i < Math.min(from + columns, slots.size()); i++)
                row.addView(slots.get(i), new LinearLayout.LayoutParams(0, full, 1));
            box.addView(row, new LinearLayout.LayoutParams(full, 0, 1));
        }
        return box;
    }

    // What to do with the game picked
    private LinearLayout panel() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16), dp(16), dp(16), dp(16));
        box.setBackground(Arcade.panel(getResources().getDisplayMetrics().density));
        int full = LinearLayout.LayoutParams.MATCH_PARENT, own = LinearLayout.LayoutParams.WRAP_CONTENT;
        title = arcade(() -> picked == null ? "" : picked.title, 2, false);
        box.addView(title, new LinearLayout.LayoutParams(full, dp(20)));
        state = words(13, Arcade.QUIET);
        state.setPadding(dp(1), dp(4), 0, dp(10));
        box.addView(state);
        play = button(true, R.string.play_large, v -> choose(picked, 0));
        box.addView(play, new LinearLayout.LayoutParams(full, own));
        last = button(false, R.string.continue_last, v -> {
            if (newest != null || reached > 0)
                choose(picked, newest != null ? Setup.SLOT + newest.slot : Setup.MISSION + 100 * reached);
        });
        box.addView(last, size(full, own, 0, 0, 8, 0, 0));
        saved = words(12, Arcade.QUIET);
        saved.setGravity(Gravity.CENTER);
        box.addView(saved, size(full, own, 0, 0, 3, 0, 0));
        ways.clear();
        int[][] names = {{R.string.attack, Setup.ATTACK}, {R.string.missions, Setup.MISSION},
            {R.string.race, Setup.SPEEDRUN}, {R.string.boss_rush, Setup.BOSS_RUSH}};
        for (int i = 0; i < names.length; i += 2) {
            LinearLayout row = new LinearLayout(this);
            for (int j = i; j < i + 2; j++) {
                int way = names[j][1];
                PlateButton button = button(false, names[j][0], v -> {
                    if (!busy)
                        startActivityForResult(PlayActivity.of(this, picked, way), WAY);
                });
                ways.add(button);
                row.addView(button, size(0, own, 1, j == i ? 0 : 4, 8, j == i ? 4 : 0, 0));
            }
            box.addView(row);
        }
        version = button(false, R.string.version, v -> chooseVersion());
        box.addView(version, size(full, own, 0, 0, 8, 0, 0));
        settings = button(false, R.string.game_settings, v -> settings(picked));
        box.addView(settings, size(full, own, 0, 0, 8, 0, 0));
        return box;
    }

    // game: null for all of them
    private void settings(Games.Game game) {
        if (!busy)
            startActivityForResult(SettingsActivity.of(this, game), SETTINGS);
    }

    private void chooseVersion() {
        String[] names = {getString(R.string.turbo), getString(R.string.normal)};
        TextView why = words(13, Arcade.QUIET, getString(R.string.version_words));
        why.setPadding(dp(24), dp(8), dp(24), dp(4));
        new AlertDialog.Builder(this)
            .setTitle(R.string.version)
            .setSingleChoiceItems(names, version(picked) == picked ? 1 : 0,
                (dialog, which) -> {
                    version(this, which == 0);
                    dialog.dismiss();
                    refresh();
                })
            .setView(why)
            .show();
    }

    private void pickGame(Games.Game g) {
        picked = g;
        refresh();
    }

    // The one ready to play that was played last, or the first
    private Games.Game lastPlayed() {
        Games.Game last = games.isEmpty() ? null : games.get(0);
        long latest = 0;
        for (Games.Game g : games) {
            long time = played().getLong(g.id, 0);
            if (time > latest && ready(g)) {
                latest = time;
                last = g;
            }
        }
        return last;
    }

    private void pick() {
        if (busy)
            return;
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        startActivityForResult(i, PICK);
    }

    // A message; with adds, also the way to the files
    private void tell(String title, String message, boolean adds) {
        AlertDialog.Builder builder =
            new AlertDialog.Builder(this).setTitle(title).setMessage(message).setPositiveButton(
                adds ? R.string.later : android.R.string.ok, null);
        if (adds)
            builder.setNeutralButton(R.string.add_sets, (dialog, which) -> pick());
        builder.show();
    }

    private SharedPreferences played() {
        return getSharedPreferences("played", MODE_PRIVATE); // Each game's id: when it was started last
    }

    // How the last game ended, if it was with an error (Game3Activity)
    static File noteFile(Context c) {
        return new File(gamesFolder(c), "ended.txt");
    }

    static void leaveNote(Context c, String note) {
        try {
            Files.write(noteFile(c).toPath(), note.getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            android.util.Log.e("GunRun", "ended.txt", e);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        try {
            if (games.contains(Games.byId("mslugxx")))
                XxFiles.settings(this, false);
        } catch (IOException e) {
            android.util.Log.e("GunRun", "settings", e);
        }
        if (Build.VERSION.SDK_INT < 33 && !language(this).equals(shownIn)) { // Changed on the page of settings
            recreate();
            return;
        }
        refresh();
        loadPictures();
        boolean played = LastLog.old(this);
        String ended = howItEnded();
        if (played || ended != null)
            writeLog(ended);
        if (ended == null) {
            startAgain();
            return;
        }
        new AlertDialog.Builder(this)
            .setTitle(R.string.stopped)
            .setMessage(ended)
            .setPositiveButton(android.R.string.ok, null)
            .setNegativeButton(R.string.log_share, (dialog, which) -> shareLog())
            .setNeutralButton(R.string.copy_text,
                (dialog, which) -> getSystemService(ClipboardManager.class)
                    .setPrimaryClip(ClipData.newPlainText("GunRun", ended)))
            .show();
    }

    // The last game ended to be started again, with other settings or another way to play
    private void startAgain() {
        if (busy || !chosenFile(this).isFile())
            return;
        Games.Game last = GameScreen.chosen(this);
        int[] again = Setup.takeAgain(Games.home(gamesFolder(this), last));
        if (again[0] != 0) {
            picked = games.contains(last) ? last : Games.byId("mslug2");
            start(last, again[0], again[1] == 1);
        }
    }

    // The error or the crash that ended the last game, once, with the end of its log; else null
    private String howItEnded() {
        String how = null;
        try {
            if (noteFile(this).isFile())
                how = new String(Files.readAllBytes(noteFile(this).toPath()), StandardCharsets.UTF_8);
            noteFile(this).delete();
            SharedPreferences seen = getSharedPreferences("ended", MODE_PRIVATE);
            if (how == null && Build.VERSION.SDK_INT >= 30)
                for (ApplicationExitInfo one :
                    getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(null, 0, 5)) {
                    int reason = one.getReason();
                    boolean crash = reason == ApplicationExitInfo.REASON_CRASH
                        || reason == ApplicationExitInfo.REASON_CRASH_NATIVE
                        || reason == ApplicationExitInfo.REASON_ANR;
                    if (!crash || one.getTimestamp() <= seen.getLong("time", 0))
                        continue;
                    seen.edit().putLong("time", one.getTimestamp()).apply();
                    how = one.toString();
                    break;
                }
            if (how == null)
                return null;
            String id = new String(Files.readAllBytes(chosenFile(this).toPath()), StandardCharsets.UTF_8).trim();
            Games.Game ended = Games.byId(id);
            File log = Game3Activity.log(Games.home(gamesFolder(this), ended == null ? Games.ALL[0] : ended));
            if (log.isFile()) {
                String text = new String(Files.readAllBytes(log.toPath()), StandardCharsets.UTF_8);
                how += "\n\n" + text.substring(Math.max(0, text.length() - 1500));
            }
        } catch (IOException e) {
            android.util.Log.e("GunRun", "ended", e);
        }
        return how;
    }

    private boolean ready(Games.Game g) {
        return ready(gamesFolder(this), g);
    }

    static boolean ready(File dir, Games.Game g) {
        return Games.missing(dir, g).isEmpty() && (!Games.neoGeo(g) || Games.missingBios(dir).isEmpty());
    }

    private String line(Games.Game g) {
        File dir = gamesFolder(this);
        long time = played().getLong(g.id, 0);
        if (!ready(g))
            return getString(R.string.to_add, Games.missing(dir, g).isEmpty() ? "neogeo" : Games.xx(g) ? "Metal Slug XX (World) (XBLA)" : g.id);
        if (!Games.damaged(dir, g).isEmpty())
            return getString(R.string.damaged_short);
        if (time == 0)
            return getString(R.string.never_played);
        return getString(R.string.played,
            DateUtils.getRelativeTimeSpanString(time, System.currentTimeMillis(), DateUtils.DAY_IN_MILLIS)
                .toString()
                .toLowerCase(Locale.getDefault()));
    }

    private void refresh() {
        boolean any = false;
        for (int i = 0; i < games.size(); i++) {
            Games.Game g = games.get(i);
            any |= ready(g);
            slots.get(i).show(line(g), ready(g), g == picked);
            slots.get(i).setEnabled(!busy);
        }
        working.setVisibility(busy ? View.VISIBLE : View.GONE);
        if (!busy)
            status.setText(any ? "" : getString(R.string.welcome));
        if (picked == null)
            return;
        boolean ready = ready(picked);
        title.invalidate();
        SpannableString words = new SpannableString("●  " + Games.year(picked) + " · " + line(picked));
        words.setSpan(new ForegroundColorSpan(ready ? Color.rgb(140, 200, 90) : Arcade.GOLD), 0, 1, 0);
        state.setText(words);
        play.show(getString(ready ? R.string.play_large : R.string.add_large));
        play.setEnabled(!busy);
        newest = ready ? newestSave(version(picked)) : null;
        boolean itself = ready && picked.id.equals("mslugxx");
        reached = itself ? Saves.lastMission(Games.home(gamesFolder(this), picked)) : 0;
        last.setVisibility(newest == null && reached == 0 ? View.GONE : View.VISIBLE);
        saved.setVisibility(newest == null && !itself ? View.GONE : View.VISIBLE);
        if (itself)
            saved.setText((reached > 0 ? getString(R.string.mission, reached) + ". " : "") + getString(R.string.by_itself));
        last.setEnabled(!busy);
        if (newest != null)
            saved.setText((newest.where.isEmpty() ? getString(R.string.saved) : newest.where) + "  ·  "
                + DateUtils.formatDateTime(this, newest.when, DateUtils.FORMAT_SHOW_DATE | DateUtils.FORMAT_SHOW_TIME));
        for (PlateButton way : ways)
            way.setEnabled(ready && !busy);
        version.setVisibility(versions(this, picked) ? View.VISIBLE : View.GONE);
        version.show(getString(R.string.version) + ": "
            + getString(version(picked) == picked ? R.string.normal : R.string.turbo) + "  ▾");
        settings.setEnabled(!busy);
    }

    // The one that fits the settings as they are now
    private Saves.Save newestSave(Games.Game g) {
        try {
            return Saves.newest(new Setup(Games.home(gamesFolder(this), g), g.id).savesNow());
        } catch (IOException e) {
            android.util.Log.e("GunRun", "saves", e);
            return null;
        }
    }

    // The game screens write them while another process runs: read again each time this screen comes back
    private void loadPictures() {
        new Thread(() -> {
            for (int i = 0; i < games.size(); i++) {
                Bitmap picture =
                    BitmapFactory.decodeFile(GameScreen.picture(gamesFolder(this), games.get(i)).getPath());
                int at = i;
                runOnUiThread(() -> slots.get(at).setPicture(picture));
            }
        }).start();
    }

    // how: 0, or what PlayActivity and Setup.variables know
    private void choose(Games.Game g, int how) {
        if (busy)
            return;
        File dir = gamesFolder(this);
        List<String> bios = Games.neoGeo(g) ? Games.missingBios(dir) : new ArrayList<>();
        List<String> files = Games.missing(dir, g);
        List<String> hurt = Games.damaged(dir, g);
        StringBuilder text = new StringBuilder();
        // (all of them missing: the set was not added yet; some: a set of another version)
        if (files.size() == g.files.length / 2)
            text.append(Games.xx(g) ? getString(R.string.add_help_xx) : getString(R.string.add_help, g.id));
        else if (!files.isEmpty())
            text.append(getString(R.string.missing, String.join(", ", files)));
        if (!bios.isEmpty())
            text.append(text.length() > 0 ? "\n\n" : "")
                .append(getString(R.string.bios_missing, String.join(", ", bios)));
        if (text.length() > 0) {
            tell(g.title, text.toString(), true);
        } else if (!hurt.isEmpty()) {
            new AlertDialog.Builder(this)
                .setTitle(g.title)
                .setMessage(getString(R.string.damaged, String.join(", ", hurt), g.id))
                .setPositiveButton(R.string.play, (dialog, which) -> begin(g, how))
                .setNeutralButton(R.string.add_sets, (dialog, which) -> pick())
                .show();
        } else {
            begin(g, how);
        }
    }

    // The home console was chosen, but its system ROM isn't there: the arcade's machine, as on the PC
    private void begin(Games.Game g, int how) {
        Games.Game which = version(g);
        try {
            File home = Games.home(gamesFolder(this), which);
            if (new Setup(home, which.id).noConsole()) {
                Setup.write(home, Setup.written("system_mode", 0));
                new AlertDialog.Builder(this)
                    .setTitle(g.title)
                    .setMessage(R.string.no_console)
                    .setPositiveButton(android.R.string.ok, (dialog, button) -> start(which, how, false))
                    .show();
                return;
            }
        } catch (IOException e) {
            android.util.Log.e("GunRun", "settings", e);
        }
        start(which, how, false);
    }

    // The game runs in a process of its own (AndroidManifest.xml): it is started once in it and never again. One still
    // closing gets two seconds to write its saves.
    private void start(Games.Game g, int how, boolean load) {
        if (busy)
            return;
        busy = true;
        status.setText(getString(R.string.starts, g.title));
        refresh();
        new Thread(() -> {
            String error = null;
            try {
                for (int i = 0; i < 20 && gameProcess() != 0; i++)
                    Thread.sleep(100);
                int pid = gameProcess();
                if (pid != 0) {
                    android.os.Process.killProcess(pid);
                    Thread.sleep(200);
                }
                Files.write(chosenFile(this).toPath(), g.id.getBytes(StandardCharsets.UTF_8));
            } catch (Exception e) {
                error = getString(R.string.no_start, e);
            }
            final String note = error;
            runOnUiThread(() -> {
                busy = false;
                if (note == null) {
                    played().edit().putLong(g.id.equals("mslug2t") && !games.contains(g) ? "mslug2" : g.id, System.currentTimeMillis()).apply();
                    startActivity(new Intent(this, screen(g))
                                      .putExtra(GameScreen.START, how)
                                      .putExtra(GameScreen.LOAD, load));
                } else {
                    tell(g.title, note, false);
                }
                refresh();
            });
        }).start();
    }

    private static Class<?> screen(Games.Game g) {
        if (Games.xx(g))
            return GameXXActivity.class;
        if (!Games.neoGeo(g))
            return Game6Activity.class;
        return Games.newEngine(g) ? Game3Activity.class : GameActivity.class;
    }

    private int gameProcess() {
        List<ActivityManager.RunningAppProcessInfo> all =
            getSystemService(ActivityManager.class).getRunningAppProcesses();
        if (all != null)
            for (ActivityManager.RunningAppProcessInfo p : all)
                if (p.processName.startsWith(getPackageName() + ":game"))
                    return p.pid;
        return 0;
    }

    // A file the other games do not know: Metal Slug XX's, or its add-on
    private boolean takeXx(File file, RomImport.Zip zip) throws IOException {
        String told = XxFiles.take(this, file,
            now -> runOnUiThread(() -> status.setText(getString(R.string.xx_unpacks, now))));
        zip.said = told.equals(XxFiles.GAME)      ? getString(R.string.xx_added)
            : told.equals(XxFiles.LEONA)          ? getString(R.string.leona_added)
            : told.contains("different version")  ? getString(R.string.xx_version)
            : told.contains("different game")     ? getString(R.string.xx_other, zip.name)
            : told.startsWith("Could not write")  ? getString(R.string.xx_full)
            : told.matches("The (package is damaged|file is damaged|game's ).*") ? getString(R.string.rom_damaged, zip.name)
                                                                                     : null;
        return told.equals(XxFiles.GAME) || told.equals(XxFiles.LEONA);
    }

    // What became of a file the player added, in the PC launcher's words
    private String words(RomCheck c) {
        boolean six = c.game != null && c.game.id.equals("mslug6");
        String set = " " + getString(six ? R.string.rom_atomiswave : c.game == null && !c.part.isEmpty() ? R.string.rom_neogeo : R.string.rom_arcade);
        String more = c.more > 0 ? getString(R.string.rom_more, c.more) : "";
        switch (c.kind) {
            case READY:
                return getString(R.string.rom_ready, c.game.title);
            case BOARD:
                return getString(R.string.rom_in, c.file);
            case NOT_OPEN:
                return getString(R.string.rom_not_open, c.file);
            case OTHER_ARCHIVE:
                return getString(R.string.rom_archive, c.file);
            case NONE:
                return getString(R.string.rom_none, c.file) + set;
            case MISSING:
                return getString(R.string.rom_missing, c.file, c.part, more) + set;
            case OTHER_VERSION:
                return getString(R.string.rom_version, c.file, c.part, more) + set;
            case DAMAGED:
                return getString(R.string.rom_damaged, c.file) + set;
            case HURT:
                return getString(R.string.damaged, c.part, c.game.id);
            case TURBO_ALONE:
                return getString(R.string.rom_turbo, c.file);
            case NEEDS_AWBIOS:
                return getString(R.string.rom_awbios);
            default:
                return getString(R.string.rom_no_neogeo);
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == SETTINGS && result == SettingsActivity.ADD_FILES)
            pick();
        if ((request == WAY || request == SAVES) && result == RESULT_OK && data != null)
            choose(Games.byId(data.getStringExtra(PlayActivity.GAME)), data.getIntExtra(PlayActivity.BEGIN, 0));
        if (request != PICK || result != RESULT_OK || data == null)
            return;
        List<Uri> uris = new ArrayList<>();
        if (data.getClipData() != null)
            for (int i = 0; i < data.getClipData().getItemCount(); i++)
                uris.add(data.getClipData().getItemAt(i).getUri());
        else if (data.getData() != null)
            uris.add(data.getData());
        busy = true;
        status.setText(R.string.copying);
        refresh();
        new Thread(() -> {
            RomImport r = new RomImport();
            Set<String> said = new LinkedHashSet<>();
            if (games.contains(Games.byId("mslugxx")))
                r.other = file -> takeXx(file, r.zips.get(r.zips.size() - 1));
            try {
                for (Uri u : uris)
                    try (InputStream in = getContentResolver().openInputStream(u)) {
                        r.zip(nameOf(u), in, gamesFolder(this));
                    }
            } catch (Exception e) {
                said.add(getString(R.string.copy_failed, e));
            }
            for (RomImport.Zip zip : r.zips)
                said.add(zip.said != null ? zip.said : words(RomCheck.of(gamesFolder(this), zip)));
            String note = String.join("\n\n", said);
            final String shown = note;
            runOnUiThread(() -> {
                busy = false;
                refresh();
                tell(getString(R.string.add), shown, false);
            });
        }).start();
    }
}
