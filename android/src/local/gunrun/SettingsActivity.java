// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the settings before a game starts, as in the PC launcher: Global settings for all games, or Game
// settings for one. The same tabs and rows with the same words (assets/rows.txt); the rest is under Advanced. A press on
// a row changes it: at once if it has two choices, else from a list.
package local.gunrun;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Rect;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public class SettingsActivity extends Look {
    private static final int[] PRESETS = {R.string.modern, R.string.modern_60, R.string.widescreen, R.string.arcade,
        R.string.custom};
    private static final int[] PRESET_WORDS = {R.string.modern_words, R.string.modern_60_words, R.string.widescreen_words,
        R.string.arcade_words, R.string.custom_words};
    static final int ADD_FILES = RESULT_FIRST_USER; // What it ends with when the player wants to add one
    private static final int ADD_MUSIC = 1, ADD_SHADERS = 2;
    private static final String MUSIC = ".+\\.(ogg|oga|flac|mp3|wav)"; // (lib/neogecomp/port/soundtrack.cpp)
    private Rows texts;
    private Games.Game game; // Null: for all of them
    private Choices.OfAll all;
    private Choices.OfGame own;
    private Choices choices;
    private String tab;
    private boolean more; // Advanced is open
    private LinearLayout list;
    private ScrollView scroll;

    static Intent of(Activity from, Games.Game game) {
        return new Intent(from, SettingsActivity.class).putExtra("game", game == null ? "" : game.id);
    }

    // Where the settings for all games are remembered
    static File everyGame(File games) {
        return new File(games, "every");
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        texts = rows(this);
        game = Games.byId(getIntent().getStringExtra("game"));
        tab = saved == null ? "Game" : saved.getString("tab");
        more = saved != null && saved.getBoolean("more");
        try {
            read();
        } catch (IOException e) {
            Log.e("GunRun", "settings", e);
            finish();
            return;
        }
        build();
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putString("tab", tab);
        out.putBoolean("more", more);
    }

    @Override
    public void onConfigurationChanged(Configuration now) {
        super.onConfigurationChanged(now);
        build();
    }

    private void read() throws IOException {
        File games = LauncherActivity.gamesFolder(this);
        List<Choices.OfGame> each = new ArrayList<>();
        for (Games.Game one : LauncherActivity.cards(this)) {
            Rows.Page page = texts.page(one.id);
            if (page == null)
                continue;
            Choices.OfGame its = new Choices.OfGame(page, Games.home(games, one));
            each.add(its);
            if (one == game)
                own = its;
        }
        all = new Choices.OfAll(each, everyGame(games));
        choices = own == null ? all : own;
    }

    private static String title(Choices.OfGame one) {
        return Games.byId(one.game).title;
    }

    private void build() {
        LinearLayout under = column();
        LinearLayout tabs = new LinearLayout(this);
        tabs.setPadding(dp(8), dp(8), dp(8), dp(4));
        HorizontalScrollView across = new HorizontalScrollView(this);
        for (String one : Rows.TABS) {
            if (!any(one))
                continue;
            PlateButton button = button(false, texts.tr(one), v -> {
                tab = one;
                more = false;
                build();
            });
            button.pick(one.equals(tab));
            tabs.addView(button, size(OWN, OWN, 0, 4, 0, 4, 0));
            if (one.equals(tab))
                across.post(() -> {
                    across.scrollTo(button.getLeft() - dp(60), 0);
                    button.requestFocus(); // (for a gamepad)
                });
        }
        across.setHorizontalScrollBarEnabled(false);
        across.addView(tabs);
        under.addView(across);
        list = column();
        int side = Math.max(12, (getResources().getConfiguration().screenWidthDp - 760) / 2);
        list.setPadding(dp(side), dp(4), dp(side), dp(16));
        scroll = new ScrollView(this);
        scroll.addView(list);
        under.addView(scroll, new LinearLayout.LayoutParams(FULL, 0, 1));
        setScreen(pageHeader(own == null ? getString(R.string.global_settings)
                                         : getString(R.string.game_settings) + "  ·  " + game.title), under);
        fill();
    }

    private boolean any(String tab) {
        for (Rows.Row row : choices.rows())
            if (row.tab.equals(tab))
                return true;
        return own == null && tab.equals("System"); // (Language)
    }

    // The rows of the tab as they are now, in the same place as before
    private void fill() {
        View focus = list.findFocus();
        Object at = focus == null ? null : focus.getTag();
        list.removeAllViews();
        if (tab.equals("Game"))
            addAbout();
        if (own == null && tab.equals("System")) {
            String now = language(this);
            List<String> names = List.of(getString(R.string.language_same), "English", "Français");
            add("language", getString(R.string.language), getString(R.string.language_words), "", names,
                Math.max(0, LANGUAGES.indexOf(now)), to -> useLanguage(LANGUAGES.get(to)));
        }
        if (tab.equals("Display") && choices.hasPresets())
            addPreset();
        boolean hidden = false;
        for (int pass = 0; pass < 2; pass++) {
            for (Rows.Row row : choices.rows())
                if (row.tab.equals(tab) && row.more == (pass == 1) && !choices.idle(row)) {
                    if (pass == 1 && !hidden) {
                        hidden = true;
                        PlateButton open = button(false, more ? R.string.advanced_hide : R.string.advanced_show, v -> {
                            more = !more;
                            fill();
                        });
                        open.setTag("advanced");
                        list.addView(open, size(FULL, OWN, 0, 0, 10, 0, 4));
                    }
                    if (pass == 0 || more)
                        add(row);
                    if (own != null && row.name.equals("custom_soundtrack"))
                        addMusic();
                }
        }
        if (tab.equals("Display") && more && choices.has("shader"))
            addShaders();
        if (own == null && tab.equals("System")) {
            addReset();
            add("licences", getString(R.string.licences), getString(R.string.licences_words), "",
                List.of(getString(R.string.licences_show)), 0, to -> showLicences());
        }
        if (own != null && tab.equals("Game") && game.id.equals("mslugxx"))
            addLeona();
        View again = at == null ? null : list.findViewWithTag(at);
        if (again != null)
            again.requestFocus();
    }

    // Whose settings these are
    private void addAbout() {
        if (own == null) {
            list.addView(words(13, Arcade.QUIET, getString(R.string.global_words, all.games.size())),
                size(FULL, OWN, 0, 2, 4, 2, 8));
            return;
        }
        List<Rows.Row> its = all.own(own);
        List<String> names = new ArrayList<>();
        for (Rows.Row row : its)
            names.add(texts.tr(row.title));
        list.addView(words(13, Arcade.QUIET, its.isEmpty() ? getString(R.string.own_settings_no)
                                                           : getString(R.string.own_settings_yes, String.join(", ", names))),
            size(FULL, OWN, 0, 2, 4, 2, 8));
        if (!its.isEmpty())
            list.addView(button(false, R.string.use_global, v -> change(() -> all.useHere(own))),
                size(OWN, OWN, 0, 0, 0, 0, 8));
    }

    private void addPreset() {
        int now = choices.preset();
        List<String> names = new ArrayList<>();
        List<Integer> to = new ArrayList<>();
        for (int i = 0; i < PRESETS.length; i++)
            if (i != Choices.MODERN_60 && i != Choices.CUSTOM || i == Choices.MODERN_60 && choices.has("fps60") || i == now) {
                names.add(getString(PRESETS[i]));
                to.add(i);
            }
        add("preset", getString(R.string.preset), getString(R.string.preset_hint) + " " + getString(PRESET_WORDS[now]), "",
            names, to.indexOf(now), picked -> {
                Rect screen = getWindowManager().getMaximumWindowMetrics().getBounds();
                int across = Math.max(screen.width(), screen.height()), high = Math.min(screen.width(), screen.height());
                if (to.get(picked) != Choices.CUSTOM)
                    choices.preset(to.get(picked), across * 100 > high * 168);
            });
    }

    private void addReset() {
        boolean usual = all.usual();
        add("reset", getString(R.string.reset), getString(R.string.reset_words), "",
            List.of(getString(usual ? R.string.reset_none : R.string.reset_do)), 0, usual ? null : to -> all.reset());
    }

    private void add(Rows.Row row) {
        List<String> names = new ArrayList<>();
        for (String one : row.choices)
            names.add(texts.tr(one));
        add(row.name, texts.tr(row.title), texts.tr(row.words), own == null ? note(row) : "", names, choices.shown(row),
            choices.locked(row) ? null : to -> choices.choose(row, to));
    }

    // Where the game looks for the Leona add-on (launcher/slug/xx/xxaddon.h)
    private File leona() {
        File all = new File(Games.home(LauncherActivity.gamesFolder(this), game), "saves/0000000000000000/58410972/00000002");
        File[] found = all.listFiles();
        for (File one : found == null ? new File[0] : found)
            if (new File(one, "0.id").isFile())
                return new File(one, "0.id");
        return null;
    }

    private void addLeona() {
        boolean there = leona() != null;
        add("leona", getString(R.string.leona), getString(there ? R.string.leona_there : R.string.leona_words), "",
            List.of(getString(there ? R.string.remove : R.string.leona_add)), 0, to -> {
                if (!there) {
                    setResult(ADD_FILES); // (the first screen's way to the files knows it)
                    finish();
                    return;
                }
                for (File one = leona(); one != null; one = leona()) {
                    Files.delete(one.toPath());
                    one.getParentFile().delete(); // (stays if anything else is in it)
                }
                // (so that it isn't put back by itself)
                Files.write(new File(Games.home(LauncherActivity.gamesFolder(this), game), "saves/leona-removed.txt").toPath(),
                    "The player removed the Leona add-on in the launcher.\n".getBytes(StandardCharsets.UTF_8));
            });
    }

    // What Your own draws with, and the folder with the player's presets: one for every game
    private void addShaders() {
        File games = LauncherActivity.gamesFolder(this), folder = Shaders.own(games);
        List<File> homes = new ArrayList<>();
        for (Choices.OfGame one : own == null ? all.games : List.of(own))
            homes.add(Games.home(games, Games.byId(one.game)));
        List<String> found = new ArrayList<>(List.of("")), names = new ArrayList<>(List.of(getString(R.string.shader_first)));
        String now = "";
        try {
            now = Shaders.chosen(homes.get(0));
            found.addAll(Shaders.presets(folder));
        } catch (IOException e) {
            Log.e("GunRun", "shaders", e);
        }
        boolean none = found.size() == 1;
        for (String one : found.subList(1, found.size()))
            names.add(one.substring(0, one.length() - Shaders.PRESET.length()));
        if (!found.contains(now)) {
            found.add(now);
            names.add(now.startsWith("more:") ? now.substring(5) : getString(R.string.shader_gone, now));
        }
        add("shader own", getString(R.string.shader_own), getString(none ? R.string.shader_own_none : R.string.shader_own_words),
            "", names, found.indexOf(now), names.size() == 1 ? null : to -> {
                for (File home : homes)
                    Shaders.choose(home, found.get(to));
                Rows.Row row = choices.row("shader");
                choices.choose(row, row.choices.size() - 1); // (Your own is the last)
            });
        int count = Shaders.entries(folder).size();
        add("shader folder", getString(R.string.shader_folder), getString(R.string.shader_folder_words), "",
            List.of(count == 0 ? getString(R.string.music_empty) : getString(R.string.music_count, count)), 0, to -> showShaders());
    }

    private void showShaders() {
        File folder = Shaders.own(LauncherActivity.gamesFolder(this));
        List<String> names = Shaders.entries(folder);
        AlertDialog.Builder box = new AlertDialog.Builder(this)
            .setTitle(R.string.shader_folder)
            .setPositiveButton(R.string.shader_add, (dialog, which) -> pick(ADD_SHADERS))
            .setNegativeButton(R.string.back, null);
        if (names.isEmpty())
            box.setMessage(R.string.shader_none);
        else
            box.setItems(names.toArray(new String[0]), (dialog, which) -> new AlertDialog.Builder(this)
                .setMessage(getString(R.string.shader_remove, names.get(which)))
                .setPositiveButton(R.string.remove, (d, w) -> {
                    change(() -> Shaders.remove(new File(folder, names.get(which))));
                    showShaders();
                })
                .setNegativeButton(android.R.string.cancel, (d, w) -> showShaders())
                .show());
        box.show();
    }

    private void showLicences() throws IOException {
        List<String> names = new ArrayList<>(List.of(getAssets().list("licences")));
        new AlertDialog.Builder(this)
            .setTitle(R.string.licences)
            .setItems(names.toArray(new String[0]), (dialog, which) -> change(() -> {
                try (InputStream in = getAssets().open("licences/" + names.get(which))) {
                    new AlertDialog.Builder(this)
                        .setTitle(names.get(which))
                        .setMessage(new String(in.readAllBytes(), StandardCharsets.UTF_8))
                        .setPositiveButton(R.string.back, (d, w) -> change(this::showLicences))
                        .show();
                }
            }))
            .setNegativeButton(R.string.back, null)
            .show();
    }

    private void pick(int what) {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                                   .addCategory(Intent.CATEGORY_OPENABLE)
                                   .setType("*/*")
                                   .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true), what);
    }

    // The folder the game reads: beside its settings (shared/slug_music.h)
    private File music() {
        return new File(Setup.settings(Games.home(LauncherActivity.gamesFolder(this), game)).getParentFile(), "soundtrack");
    }

    private List<String> songs() {
        List<String> names = new ArrayList<>();
        String[] all = music().list();
        for (String one : all == null ? new String[0] : all)
            if (one.toLowerCase(Locale.ROOT).matches(MUSIC))
                names.add(one);
        names.sort(String.CASE_INSENSITIVE_ORDER);
        return names;
    }

    // The PC opens the folder itself: an app's own can't be opened on a phone, so its files are shown here
    private void addMusic() {
        int count = songs().size();
        add("soundtrack", getString(R.string.music), getString(R.string.music_words), "",
            List.of(count == 0 ? getString(R.string.music_empty) : getString(R.string.music_count, count)), 0,
            to -> showMusic());
    }

    private void showMusic() {
        List<String> names = songs();
        AlertDialog.Builder box = new AlertDialog.Builder(this)
            .setTitle(R.string.music)
            .setPositiveButton(R.string.music_add, (dialog, which) -> pick(ADD_MUSIC))
            .setNeutralButton(R.string.music_names, (dialog, which) -> showSongNames())
            .setNegativeButton(R.string.back, null);
        if (names.isEmpty())
            box.setMessage(R.string.music_none);
        else
            box.setItems(names.toArray(new String[0]), (dialog, which) -> new AlertDialog.Builder(this)
                .setMessage(getString(R.string.music_remove, names.get(which)))
                .setPositiveButton(R.string.remove, (d, w) -> {
                    new File(music(), names.get(which)).delete();
                    fill();
                    showMusic();
                })
                .setNegativeButton(android.R.string.cancel, (d, w) -> showMusic())
                .show());
        box.show();
    }

    // songs.txt: the game writes it when it starts
    private void showSongNames() {
        String text = "";
        try {
            File list = new File(music(), "songs.txt");
            if (list.isFile())
                text = new String(Files.readAllBytes(list.toPath()), StandardCharsets.UTF_8);
        } catch (IOException e) {
            Log.e("GunRun", "songs.txt", e);
        }
        new AlertDialog.Builder(this)
            .setTitle(R.string.music_names)
            .setMessage(text.isEmpty() ? getString(R.string.music_no_names) : text)
            .setPositiveButton(android.R.string.ok, (dialog, which) -> showMusic())
            .show();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        boolean shaders = request == ADD_SHADERS;
        if (!shaders && request != ADD_MUSIC || result != RESULT_OK || data == null)
            return;
        List<Uri> files = new ArrayList<>();
        if (data.getClipData() != null)
            for (int i = 0; i < data.getClipData().getItemCount(); i++)
                files.add(data.getClipData().getItemAt(i).getUri());
        else if (data.getData() != null)
            files.add(data.getData());
        File folder = shaders ? Shaders.own(LauncherActivity.gamesFolder(this)) : music();
        AlertDialog wait = new AlertDialog.Builder(this).setMessage(R.string.copying).setCancelable(false).show();
        new Thread(() -> {
            List<String> not = new ArrayList<>();
            String wrong = "";
            try {
                Files.createDirectories(folder.toPath());
                for (Uri file : files) {
                    String name = nameOf(file).replaceAll("[/\\\\]", "_");
                    if (shaders) {
                        if (!Shaders.add(() -> open(file), name, folder))
                            not.add(name);
                        continue;
                    }
                    if (!name.toLowerCase(Locale.ROOT).matches(MUSIC)) {
                        not.add(name);
                        continue;
                    }
                    File part = new File(folder, name + ".part");
                    try (InputStream in = getContentResolver().openInputStream(file)) {
                        Files.copy(in, part.toPath(), StandardCopyOption.REPLACE_EXISTING);
                        Files.move(part.toPath(), new File(folder, name).toPath(), StandardCopyOption.REPLACE_EXISTING);
                    } finally {
                        part.delete();
                    }
                }
            } catch (Exception e) {
                wrong = getString(R.string.copy_failed, e);
            }
            if (!not.isEmpty())
                wrong += (wrong.isEmpty() ? "" : "\n\n") + getString(shaders ? R.string.shader_not : R.string.music_not, String.join(", ", not));
            String said = wrong;
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed())
                    return;
                wait.dismiss();
                fill();
                if (said.isEmpty() && shaders)
                    showShaders();
                else if (said.isEmpty())
                    showMusic();
                else
                    new AlertDialog.Builder(this).setMessage(said).setPositiveButton(android.R.string.ok, null).show();
            });
        }).start();
    }

    private InputStream open(Uri file) throws IOException {
        InputStream in = getContentResolver().openInputStream(file);
        if (in == null)
            throw new IOException(String.valueOf(file.getLastPathSegment()));
        return in;
    }

    // Which games a row is for, and which have another choice of their own
    private String note(Rows.Row row) {
        List<Choices.OfGame> in = all.with(row);
        List<String> with = new ArrayList<>(), without = new ArrayList<>(), others = new ArrayList<>(),
                     words = new ArrayList<>();
        for (Choices.OfGame one : all.games) {
            boolean its = false;
            for (Rows.Row other : one.rows())
                its |= other.title.equals(row.title) && !other.tab.isEmpty();
            if (!in.contains(one) && !its)
                without.add(title(one));
            if (in.contains(one))
                with.add(title(one));
            else if (its)
                others.add(getString(R.string.its_own, title(one)));
        }
        if (!without.isEmpty())
            words.add(with.size() <= 3      ? getString(R.string.only_in, together(with))
                    : without.size() <= 3 ? getString(R.string.not_in, together(without))
                                            : getString(R.string.in_some, with.size(), all.games.size()));
        words.addAll(others);
        List<String> differ = new ArrayList<>();
        for (Choices.OfGame one : in)
            if (all.differs(row, one))
                differ.add(title(one));
        if (!differ.isEmpty())
            words.add(getString(R.string.differs, String.join(", ", differ)));
        return String.join(" ", words);
    }

    private String together(List<String> names) {
        int last = names.size() - 1;
        return last < 1 ? String.join("", names)
                        : String.join(", ", names.subList(0, last)) + getString(R.string.and) + names.get(last);
    }

    private interface Change {
        void to(int choice) throws IOException;
    }

    private interface Act {
        void run() throws IOException;
    }

    private void change(Act act) {
        try {
            act.run();
        } catch (IOException e) {
            Log.e("GunRun", "settings", e);
            new AlertDialog.Builder(this).setMessage(e.toString()).setPositiveButton(android.R.string.ok, null).show();
        }
        fill();
    }

    // change: null when there is nothing to choose now
    private void add(String tag, String title, String about, String note, List<String> names, int now, Change change) {
        LinearLayout row = new LinearLayout(this);
        row.setTag(tag);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(9), dp(10), dp(9));
        row.setMinimumHeight(dp(52));
        StateListDrawable ground = new StateListDrawable();
        ground.addState(new int[] {android.R.attr.state_pressed}, plate(Arcade.BUTTON, false));
        ground.addState(new int[] {android.R.attr.state_focused}, plate(Arcade.PANEL, true));
        ground.addState(new int[0], plate(Arcade.PANEL, false));
        row.setBackground(ground);
        LinearLayout left = column();
        left.addView(words(15, Arcade.TEXT, title));
        left.addView(words(12.5f, Arcade.QUIET, about), size(OWN, OWN, 0, 0, 2, 0, 0));
        if (!note.isEmpty())
            left.addView(words(12.5f, Arcade.GOLD, note), size(OWN, OWN, 0, 0, 2, 0, 0));
        row.addView(left, new LinearLayout.LayoutParams(0, OWN, 1));
        String shown = now >= 0 && now < names.size() ? names.get(now) : "";
        TextView value = words(14, change == null ? Arcade.QUIET : Arcade.GOLD, shown + (names.size() > 2 ? "  ▾" : ""));
        value.setGravity(Gravity.CENTER);
        value.setBackground(plate(Arcade.BUTTON, false));
        value.setPadding(dp(10), dp(8), dp(10), dp(8));
        value.setMinWidth(dp(72));
        value.setMaxWidth(dp(150));
        row.addView(value, size(OWN, OWN, 0, 12, 0, 0, 0));
        row.setContentDescription(title + ": " + shown + ". " + about + " " + note);
        row.setFocusable(true);
        row.setDefaultFocusHighlightEnabled(false);
        row.setEnabled(change != null);
        row.setOnClickListener(v -> {
            if (names.size() <= 2)
                change(() -> change.to(names.size() == 2 ? 1 - now : 0));
            else
                new AlertDialog.Builder(this)
                    .setTitle(title)
                    .setSingleChoiceItems(names.toArray(new String[0]), now, (dialog, which) -> {
                        dialog.dismiss();
                        change(() -> change.to(which));
                    })
                    .show();
        });
        list.addView(row, size(FULL, OWN, 0, 0, 3, 0, 3));
    }

    private GradientDrawable plate(int color, boolean framed) {
        GradientDrawable made = new GradientDrawable();
        made.setColor(color);
        made.setCornerRadius(dp(4));
        made.setStroke(dp(framed ? 2 : 1), framed ? Arcade.GOLD : Arcade.mix(color, Color.BLACK, 0.55f));
        return made;
    }
}
