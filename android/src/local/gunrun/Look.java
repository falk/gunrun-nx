// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: what the first screen and its pages (PlayActivity, SettingsActivity) are built of: the PC
// launcher's ground, header, words and buttons, the pictures in assets/intro, and the app's language.
package local.gunrun;

import android.app.Activity;
import android.app.LocaleManager;
import android.content.Context;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.BitmapDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.LocaleList;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.Locale;
import java.util.function.Supplier;

abstract class Look extends Activity {
    static final int FULL = LinearLayout.LayoutParams.MATCH_PARENT, OWN = LinearLayout.LayoutParams.WRAP_CONTENT;
    static final List<String> LANGUAGES = List.of("", "en", "fr"); // "": the phone's

    static String language(Context c) {
        if (Build.VERSION.SDK_INT >= 33) {
            LocaleList now = c.getSystemService(LocaleManager.class).getApplicationLocales();
            return now.isEmpty() ? "" : now.get(0).getLanguage();
        }
        return c.getSharedPreferences("app", MODE_PRIVATE).getString("language", "");
    }

    // Android 13 and later keep an app's language themselves, for its games too
    @Override
    protected void attachBaseContext(Context base) {
        String language = Build.VERSION.SDK_INT < 33 ? language(base) : "";
        if (!language.isEmpty()) {
            Configuration now = new Configuration(base.getResources().getConfiguration());
            now.setLocales(new LocaleList(Locale.forLanguageTag(language)));
            base = base.createConfigurationContext(now);
        }
        super.attachBaseContext(base);
    }

    void useLanguage(String language) {
        if (Build.VERSION.SDK_INT >= 33) {
            getSystemService(LocaleManager.class)
                .setApplicationLocales(
                    language.isEmpty() ? LocaleList.getEmptyLocaleList() : LocaleList.forLanguageTags(language));
            return;
        }
        getSharedPreferences("app", MODE_PRIVATE).edit().putString("language", language).commit();
        recreate();
    }

    static Rows rows(Context c) {
        try (Reader from = new InputStreamReader(c.getAssets().open("rows.txt"), StandardCharsets.UTF_8)) {
            Rows rows = new Rows(from);
            if (!GameScreen.hdr(c))
                for (Rows.Page page : rows.pages.values())
                    page.rows.removeIf(row -> row.name.equals("hdr"));
            rows.inFrench = c.getResources().getConfiguration().getLocales().get(0).getLanguage().equals("fr");
            return rows;
        } catch (IOException e) {
            throw new IllegalStateException(e); // (it is in every APK: tools/android_apk.py)
        }
    }

    // What a file the player picked is called
    String nameOf(Uri file) {
        try (Cursor found = getContentResolver().query(file, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (found != null && found.moveToFirst() && found.getString(0) != null)
                return found.getString(0);
        } catch (RuntimeException e) {
            android.util.Log.w("GunRun", "name", e);
        }
        return file.getLastPathSegment() == null ? "?" : file.getLastPathSegment();
    }

    int dp(float size) {
        return Math.round(size * getResources().getDisplayMetrics().density);
    }

    // Beside each other, not under
    boolean wide() {
        Configuration screen = getResources().getConfiguration();
        return screen.screenWidthDp >= 600 && screen.screenWidthDp > screen.screenHeightDp;
    }

    TextView words(float size, int color) {
        TextView view = new TextView(this);
        view.setTextSize(size);
        view.setTextColor(color);
        return view;
    }

    TextView words(float size, int color, CharSequence text) {
        TextView view = words(size, color);
        view.setText(text);
        return view;
    }

    PlateButton button(boolean large, CharSequence words, View.OnClickListener act) {
        PlateButton button = new PlateButton(this, large);
        button.show(words.toString());
        button.setOnClickListener(act);
        return button;
    }

    PlateButton button(boolean large, int words, View.OnClickListener act) {
        return button(large, getString(words), act);
    }

    LinearLayout column() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        return box;
    }

    LinearLayout.LayoutParams size(int width, int height, float weight, int left, int top, int right, int bottom) {
        LinearLayout.LayoutParams all = new LinearLayout.LayoutParams(width, height, weight);
        all.setMargins(dp(left), dp(top), dp(right), dp(bottom));
        return all;
    }

    // A picture of the PC launcher's own, as wide as there is room. high: its height for a width of 1
    ImageView picture(String name, float high) {
        ImageView view = new ImageView(this) {
            @Override
            protected void onMeasure(int width, int height) {
                super.onMeasure(width, height);
                int across = MeasureSpec.getSize(width);
                setMeasuredDimension(across, Math.round(across * high));
            }
        };
        view.setScaleType(ImageView.ScaleType.FIT_XY);
        show(view, name);
        return view;
    }

    void show(ImageView view, String name) {
        Bitmap made = null;
        try (InputStream in = getAssets().open("intro/" + name + ".webp")) {
            made = BitmapFactory.decodeStream(in);
        } catch (IOException e) {
            android.util.Log.w("GunRun", name); // (an app made without the pictures)
        }
        view.setImageDrawable(made == null ? null : new BitmapDrawable(getResources(), made));
        view.setVisibility(made == null ? View.GONE : View.VISIBLE);
    }

    // Words in the gold letters, as large as fit
    View arcade(Supplier<String> words, float unit, boolean centered) {
        View view = new View(this) {
            private final Paint paint = new Paint();
            @Override
            protected void onDraw(Canvas canvas) {
                String now = words.get();
                float size = Arcade.unit(now, getWidth() - dp(6), dp(unit));
                float left = centered ? (getWidth() - Arcade.width(now) * size) / 2 : dp(2);
                Arcade.words(canvas, paint, now, left, (getHeight() - 7 * size) / 2, size, 0);
            }
        };
        view.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO); // (what it says is said elsewhere)
        view.setMinimumHeight(dp(unit * 7 + 6));
        return view;
    }

    // The whole screen: the header, the stripe and what is under them, on the camouflage
    void setScreen(View header, View under) {
        LinearLayout all = column();
        all.setBackground(Arcade.camouflage(getResources().getDisplayMetrics().density));
        all.addView(header);
        all.addView(new View(this) {
            private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override
            protected void onDraw(Canvas canvas) {
                Arcade.stripe(canvas, paint, 0, 0, getWidth(), getHeight());
            }
        }, new LinearLayout.LayoutParams(FULL, dp(5)));
        all.addView(under, new LinearLayout.LayoutParams(FULL, 0, 1));
        // (the app draws under Android's bars and the camera: what is to be read and touched stays beside them)
        all.setOnApplyWindowInsetsListener((v, insets) -> {
            android.graphics.Insets i =
                insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            v.setPadding(i.left, i.top, i.right, i.bottom);
            return WindowInsets.CONSUMED;
        });
        setContentView(all);
        GameScreen.hideBars(this);
    }

    // A page's header: back, and what the page is
    LinearLayout pageHeader(String title) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(4), dp(12), dp(4));
        row.setBackgroundColor(Arcade.PANEL);
        row.addView(button(false, "< " + getString(R.string.back), v -> onBackPressed()));
        TextView words = words(17, Arcade.TEXT, title);
        words.setMaxLines(2);
        row.addView(words, size(0, OWN, 1, 14, 0, 0, 0));
        return row;
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus)
            GameScreen.hideBars(this);
    }
}
