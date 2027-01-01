// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the PC launcher's page Saves: every save of every game, the newest first, to play on from. A phone
// has no folder to copy them from, so here they also go out of the app as a zip, and in again (SaveFiles).
package local.gunrun;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.text.format.DateUtils;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipException;

public class SavesActivity extends Look {
    private static final int OUT = 1, IN = 2;
    private static boolean working; // (the thread goes on when the page is made anew)
    private File games;
    private List<Entry> saves = new ArrayList<>();

    private static final class Entry {
        final Games.Game game; // (2 Turbo has saves of its own)
        final Saves.Save save;
        Entry(Games.Game game, Saves.Save save) {
            this.game = game;
            this.save = save;
        }
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        games = LauncherActivity.gamesFolder(this);
        for (Games.Game game : Games.ALL)
            if (Games.home(games, game).isDirectory() && !game.id.equals("mslugxx"))
                try {
                    new Setup(Games.home(games, game), game.id).saves(); // (those of an older app to their places)
                } catch (IOException e) {
                    Log.e("GunRun", "saves", e);
                }
    }

    @Override
    protected void onResume() {
        super.onResume();
        build();
    }

    @Override
    public void onConfigurationChanged(Configuration now) {
        super.onConfigurationChanged(now);
        build();
    }

    private void look() {
        saves = new ArrayList<>();
        for (Games.Game card : LauncherActivity.cards(this))
            for (Saves.Save save : Saves.all(Games.home(games, card)))
                saves.add(new Entry(save.turbo ? Games.byId("mslug2t") : card, save));
        saves.sort((a, b) -> Long.compare(b.save.when, a.save.when));
    }

    private void build() {
        look();
        LinearLayout list = column();
        int side = Math.max(12, (getResources().getConfiguration().screenWidthDp - 760) / 2);
        list.setPadding(dp(side), dp(8), dp(side), dp(16));
        list.addView(words(13, Arcade.QUIET, getString(R.string.saves_words)), size(FULL, OWN, 0, 2, 0, 2, 8));
        LinearLayout row = new LinearLayout(this);
        PlateButton out = button(false, R.string.saves_out, v -> {
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("application/zip");
            i.putExtra(Intent.EXTRA_TITLE, "GunRun saves.zip");
            startActivityForResult(i, OUT);
        });
        out.setEnabled(!working && SaveFiles.any(games));
        PlateButton in = button(false, R.string.saves_in, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, IN);
        });
        in.setEnabled(!working);
        row.addView(out, size(0, OWN, 1, 0, 0, 4, 0));
        row.addView(in, size(0, OWN, 1, 4, 0, 0, 0));
        list.addView(row, size(FULL, OWN, 0, 0, 0, 0, 8));
        if (saves.isEmpty())
            list.addView(words(14, Arcade.TEXT, getString(R.string.saves_none)), size(FULL, OWN, 0, 2, 10, 2, 0));
        for (Entry one : saves)
            list.addView(row(one), size(FULL, OWN, 0, 0, 3, 0, 3));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(list);
        setScreen(pageHeader(getString(R.string.saves)), scroll);
    }

    private View row(Entry one) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(8), dp(7), dp(10), dp(7));
        row.setBackgroundColor(Arcade.PANEL);
        ImageView look = new ImageView(this);
        look.setBackgroundColor(Color.BLACK);
        int[] dots = Saves.picture(one.save.file);
        if (dots != null)
            look.setImageBitmap(Bitmap.createBitmap(dots, 2, dots[0], dots[0], dots[1], Bitmap.Config.ARGB_8888));
        row.addView(look, new LinearLayout.LayoutParams(dp(112), dp(63)));
        LinearLayout text = column();
        text.addView(words(15, Arcade.TEXT, one.game.title));
        List<String> parts = new ArrayList<>();
        parts.add(one.save.slot == 100 ? getString(R.string.autosave)
                : one.save.slot > 0    ? getString(R.string.slot, one.save.slot)
                                       : getString(R.string.left_off));
        parts.add(getString(one.save.full ? R.string.full_width : R.string.original_area));
        if (one.save.console)
            parts.add(getString(R.string.differs_machine));
        if (!one.save.where.isEmpty())
            parts.add(one.save.where);
        parts.add(DateUtils.formatDateTime(this, one.save.when, DateUtils.FORMAT_SHOW_DATE | DateUtils.FORMAT_SHOW_TIME));
        text.addView(words(12.5f, Arcade.QUIET, String.join("  ·  ", parts)), size(OWN, OWN, 0, 0, 2, 0, 0));
        boolean ready = LauncherActivity.ready(games, one.game);
        if (!ready)
            text.addView(words(12.5f, Arcade.GOLD,
                             Games.missing(games, one.game).isEmpty() ? getString(R.string.needs_neogeo)
                                                                      : getString(R.string.needs_set, one.game.id)),
                size(OWN, OWN, 0, 0, 2, 0, 0));
        row.addView(text, size(0, OWN, 1, 12, 0, 10, 0));
        PlateButton load = button(false, R.string.load, v -> load(one));
        load.setEnabled(ready && !working);
        load.setContentDescription(getString(R.string.load) + ": " + one.game.title + ", " + String.join(", ", parts));
        row.addView(load);
        return row;
    }

    // The save as the game's settings are now, or after asking to switch them
    private void load(Entry one) {
        Games.Game card = one.save.turbo ? Games.byId("mslug2") : one.game;
        File home = Games.home(games, one.game);
        Map<String, Integer> now;
        try {
            now = Setup.read(home);
        } catch (IOException e) {
            tell(e.toString());
            return;
        }
        boolean wide = now.getOrDefault("shape", 0) != 2, full = wide && now.getOrDefault("area", 0) == 0,
                console = now.getOrDefault("system_mode", 0) == 1;
        boolean machine = !one.game.id.equals("mslug6");
        if (LauncherActivity.version(this, card) == one.game && full == one.save.full
            && (!machine || console == one.save.console)) {
            begin(card, one.save.slot);
            return;
        }
        List<String> to = new ArrayList<>();
        to.add(getString(one.save.full ? R.string.in_full : R.string.in_original));
        if (card.id.equals("mslug2"))
            to.add(one.save.turbo ? "Turbo" : getString(R.string.in_version));
        if (machine)
            to.add(getString(one.save.console ? R.string.in_console : R.string.in_arcade));
        String words = getString(R.string.switch_words, String.join(", ", to), card.title)
            + (one.save.full && !wide ? " " + getString(R.string.switch_shape) : "") + " "
            + getString(R.string.switch_others);
        new AlertDialog.Builder(this)
            .setTitle(R.string.switch_load)
            .setMessage(words)
            .setPositiveButton(R.string.switch_do,
                (dialog, which) -> {
                    Map<String, Object> changes = new LinkedHashMap<>();
                    changes.put("area", one.save.full ? 0 : 1);
                    if (one.save.full && !wide)
                        changes.put("shape", 0); // (4:3 always has the original play area)
                    if (machine)
                        changes.putAll(Setup.written("system_mode", one.save.console ? 1 : 0));
                    try {
                        Setup.write(home, changes);
                    } catch (IOException e) {
                        tell(e.toString());
                        return;
                    }
                    if (card.id.equals("mslug2"))
                        LauncherActivity.version(this, one.save.turbo);
                    begin(card, one.save.slot);
                })
            .setNegativeButton(android.R.string.cancel, null)
            .show();
    }

    private void begin(Games.Game card, int slot) {
        setResult(Activity.RESULT_OK,
            new Intent().putExtra(PlayActivity.GAME, card.id).putExtra(PlayActivity.BEGIN, Setup.SLOT + slot));
        finish();
    }

    private void tell(String words) {
        if (!isFinishing() && !isDestroyed())
            new AlertDialog.Builder(this).setMessage(words).setPositiveButton(android.R.string.ok, null).show();
    }

    private interface Work {
        String run() throws IOException; // What to say after it, or null
    }

    private void work(Work work) {
        working = true;
        build();
        new Thread(() -> {
            String said;
            try {
                said = work.run();
            } catch (ZipException e) {
                said = getString(R.string.saves_not_here);
            } catch (Exception e) {
                said = getString(R.string.copy_failed, e);
            }
            String words = said;
            runOnUiThread(() -> {
                working = false;
                build();
                if (words != null)
                    tell(words);
            });
        }).start();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null || working)
            return;
        Uri file = data.getData();
        if (request == OUT)
            work(() -> {
                try (OutputStream to = getContentResolver().openOutputStream(file, "wt")) {
                    SaveFiles.write(games, to);
                }
                return getString(R.string.saves_out_done);
            });
        else
            work(() -> {
                File copy = new File(games, "saves-in.zip");
                try (InputStream in = getContentResolver().openInputStream(file)) {
                    Files.copy(in, copy.toPath(), StandardCopyOption.REPLACE_EXISTING);
                }
                int[] found = {0, 0};
                boolean asks = false;
                try {
                    found = SaveFiles.look(copy, games);
                    asks = found[1] > 0;
                    return found[0] == 0 ? getString(R.string.saves_not_here) : asks ? null : in(copy, false);
                } finally {
                    if (!asks)
                        copy.delete();
                    else {
                        int there = found[1];
                        runOnUiThread(() -> ask(copy, there));
                    }
                }
            });
    }

    private String in(File copy, boolean replace) throws IOException {
        return getString(R.string.saves_in_done, SaveFiles.take(copy, games, replace));
    }

    private void ask(File copy, int there) {
        if (isFinishing() || isDestroyed())
            return;
        new AlertDialog.Builder(this)
            .setTitle(R.string.saves_in)
            .setMessage(getString(R.string.saves_there, there))
            .setPositiveButton(R.string.saves_replace, (dialog, which) -> take(copy, true))
            .setNeutralButton(R.string.saves_keep, (dialog, which) -> take(copy, false))
            .setNegativeButton(android.R.string.cancel, (dialog, which) -> copy.delete())
            .setOnCancelListener(dialog -> copy.delete())
            .show();
    }

    private void take(File copy, boolean replace) {
        work(() -> {
            try {
                return in(copy, replace);
            } finally {
                copy.delete();
            }
        });
    }
}
