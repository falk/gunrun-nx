// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the other ways to play a game, as in the PC launcher's Library: Pick a mission, Score attack,
// Speedrun and Boss Rush. The first screen starts what is picked (Setup.variables knows the numbers).
package local.gunrun;

import android.app.Activity;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

public class PlayActivity extends Look {
    static final String GAME = "game", WAY = "way", BEGIN = "begin";
    private Games.Game game;
    private Rows.Page page;
    private int way, mission, boss;

    static Intent of(Activity from, Games.Game game, int way) {
        return new Intent(from, PlayActivity.class).putExtra(GAME, game.id).putExtra(WAY, way);
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        game = Games.byId(getIntent().getStringExtra(GAME));
        way = getIntent().getIntExtra(WAY, Setup.MISSION);
        page = rows(this).page(game.id);
        if (saved != null) {
            mission = saved.getInt("mission");
            boss = saved.getInt("boss");
        }
        build();
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putInt("mission", mission);
        out.putInt("boss", boss);
    }

    @Override
    public void onConfigurationChanged(Configuration now) {
        super.onConfigurationChanged(now);
        build();
    }

    // From a mission's parts back to the missions
    @Override
    public void onBackPressed() {
        if (mission == 0) {
            super.onBackPressed();
            return;
        }
        int before = mission;
        mission = 0;
        build(before - 1);
    }

    private void begin(int start) {
        setResult(RESULT_OK, new Intent().putExtra(GAME, game.id).putExtra(BEGIN, start));
        finish();
    }

    private void build() {
        build(way == Setup.BOSS_RUSH ? boss : 0);
    }

    // focus: which of the list's
    private void build(int focus) {
        List<View> list = new ArrayList<>();
        int title;
        View about = null;
        if (way == Setup.MISSION) {
            title = R.string.missions;
            if (mission == 0)
                for (int i = 1; i <= page.missions.size(); i++) {
                    int number = i;
                    list.add(place(i + "-0", missionName(i), false, v -> {
                        mission = number;
                        build();
                    }));
                }
            else
                parts(list);
        } else if (way == Setup.BOSS_RUSH) {
            title = R.string.boss_rush;
            about = about(boss == 0 ? "bossrush" : null, boss == 0 ? R.string.rush_what : R.string.one_boss_what,
                boss == 0 ? R.string.rush_rules : R.string.one_boss_rules);
            for (int i = 0; i <= page.bosses.size(); i++) {
                int number = i;
                list.add(place(i == 0 ? null : i + "-boss", i == 0 ? getString(R.string.all_bosses) : page.bosses.get(i - 1),
                    boss == i, v -> {
                        boss = number;
                        build();
                    }));
            }
        } else if (way == Setup.ATTACK) {
            title = R.string.attack;
            about = about("attack", R.string.attack_what,
                game.id.equals("mslugxx") ? R.string.attack_rules_xx : R.string.attack_rules);
        } else {
            title = R.string.race;
            about = about("speedrun", R.string.race_what, R.string.race_rules);
        }
        setScreen(pageHeader(getString(title) + "  ·  " + (mission == 0 ? game.title : missionName(mission))),
            under(about, list));
        if (!list.isEmpty())
            list.get(Math.min(focus, list.size() - 1)).requestFocus(); // (for a gamepad)
    }

    private String missionName(int number) {
        return getString(R.string.mission, number) + ": " + page.missions.get(number - 1).where;
    }

    // Its beginning, its later parts and its boss
    private void parts(List<View> list) {
        List<String> names = page.missions.get(mission - 1).parts;
        for (int i = 0; i <= names.size(); i++) {
            String name = i == 0 ? getString(R.string.beginning)
                                 : getString(R.string.part, i + 1)
                    + (names.get(i - 1).isEmpty() ? "" : ": " + names.get(i - 1));
            int start = Setup.MISSION + 100 * mission + i;
            list.add(place(mission + "-" + i, name, false, v -> begin(start)));
        }
        if (page.boss > 0)
            list.add(place(mission + "-boss", getString(R.string.boss), false,
                v -> begin(Setup.MISSION + 100 * mission + page.boss)));
    }

    private View under(View about, List<View> list) {
        LinearLayout places = column();
        int columns = wide() && about == null ? 2 : 1;
        for (int i = 0; i < list.size(); i += columns) {
            LinearLayout row = new LinearLayout(this);
            for (int j = i; j < i + columns; j++)
                row.addView(j < list.size() ? list.get(j) : new View(this), size(0, dp(72), 1, 4, 4, 4, 4));
            places.addView(row);
        }
        places.setPadding(dp(8), dp(8), dp(8), dp(8));
        if (about == null)
            return scrolled(places);
        if (list.isEmpty()) {
            LinearLayout middle = new LinearLayout(this);
            middle.setGravity(Gravity.CENTER);
            middle.setPadding(dp(12), dp(10), dp(12), dp(10));
            int across = Math.min(getResources().getConfiguration().screenWidthDp - 24, 520);
            middle.addView(about, new LinearLayout.LayoutParams(dp(across), OWN));
            return scrolled(middle);
        }
        LinearLayout both = new LinearLayout(this);
        if (wide()) {
            both.addView(scrolled(about), size(0, FULL, 1, 12, 10, 4, 10));
            both.addView(scrolled(places), new LinearLayout.LayoutParams(0, FULL, 1));
            return both;
        }
        both.setOrientation(LinearLayout.VERTICAL);
        both.addView(about, size(FULL, OWN, 0, 12, 10, 12, 0));
        both.addView(places);
        return scrolled(both);
    }

    private ScrollView scrolled(View what) {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(what instanceof LinearLayout && ((LinearLayout) what).getGravity() == Gravity.CENTER);
        scroll.setVerticalScrollBarEnabled(false);
        scroll.addView(what);
        return scroll;
    }

    // What a way to play is, its rules and Start. picture: null for the boss picked
    private View about(String picture, int what, int rules) {
        LinearLayout box = column();
        box.setPadding(dp(16), dp(16), dp(16), dp(16));
        box.setBackground(Arcade.panel(getResources().getDisplayMetrics().density));
        ImageView look = picture != null ? picture(picture, 60 / 164f) : picture(placePicture(boss + "-boss"), 224 / 400f);
        box.addView(look, new LinearLayout.LayoutParams(FULL, OWN));
        box.addView(words(15, Arcade.TEXT, getString(what)), size(FULL, OWN, 0, 0, 10, 0, 0));
        if (way == Setup.BOSS_RUSH && boss > 0)
            box.addView(words(15, Arcade.GOLD, getString(R.string.mission, boss) + ": " + page.bosses.get(boss - 1)),
                size(FULL, OWN, 0, 0, 6, 0, 0));
        box.addView(words(13, Arcade.QUIET, getString(rules)), size(FULL, OWN, 0, 0, 6, 0, 0));
        if (way == Setup.ATTACK) {
            Scores.Score best =
                Scores.best(new File(Games.home(LauncherActivity.gamesFolder(this), game), "saves/score_attack.txt"));
            box.addView(words(15, Arcade.TEXT, best == null ? getString(R.string.no_score)
                                                            : getString(R.string.best_score, best.points())),
                size(FULL, OWN, 0, 0, 10, 0, 0));
            if (best != null && !how(best).isEmpty())
                box.addView(words(13, Arcade.QUIET, how(best)));
        }
        PlateButton start = button(true, R.string.begin, v -> begin(way == Setup.BOSS_RUSH ? way + boss : way));
        box.addView(start, size(FULL, OWN, 0, 0, 12, 0, 0));
        if (way != Setup.BOSS_RUSH)
            start.requestFocus();
        return box;
    }

    // What was other than usual
    private String how(Scores.Score score) {
        int[] names = {R.string.differs_area, R.string.differs_speed, R.string.differs_machine, R.string.differs_version,
            R.string.differs_rapid, R.string.differs_vulcan};
        List<String> all = new ArrayList<>();
        for (int i : score.differs())
            all.add(getString(names[i]));
        return String.join(", ", all);
    }

    private String placePicture(String place) {
        return "place-" + page.game + "-" + place;
    }

    // One to pick: its picture and its name. The pad's focus and the one picked have a gold frame
    private View place(String picture, String name, boolean picked, View.OnClickListener act) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(4), dp(4), dp(10), dp(4));
        StateListDrawable ground = new StateListDrawable();
        ground.addState(new int[] {android.R.attr.state_pressed}, plate(Arcade.mix(Arcade.BUTTON, Color.WHITE, 0.2f), true));
        ground.addState(new int[] {android.R.attr.state_focused}, plate(Arcade.BUTTON, true));
        ground.addState(new int[0], plate(Arcade.BUTTON, picked));
        row.setBackground(ground);
        ImageView look = new ImageView(this);
        look.setScaleType(ImageView.ScaleType.CENTER_CROP);
        show(look, picture == null ? "bossrush" : placePicture(picture));
        row.addView(look, new LinearLayout.LayoutParams(dp(114), FULL));
        row.addView(words(15, picked ? Arcade.GOLD : Arcade.TEXT, name), size(0, OWN, 1, 12, 0, 0, 0));
        row.setFocusable(true);
        row.setDefaultFocusHighlightEnabled(false);
        row.setContentDescription(name);
        row.setOnClickListener(act);
        return row;
    }

    private GradientDrawable plate(int color, boolean framed) {
        GradientDrawable made = new GradientDrawable();
        made.setColor(color);
        made.setCornerRadius(dp(4));
        made.setStroke(dp(framed ? 2 : 1.5f), framed ? Arcade.GOLD : Arcade.mix(color, Color.BLACK, 0.55f));
        return made;
    }
}
