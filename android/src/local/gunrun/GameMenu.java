// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: what the game tells the app (shared/slug_app.h), of its own menu most of all. While it is open, the touch controls make room, and the
// fingers reach the menu itself. Android's Back opens it, then goes back in it.
package local.gunrun;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.view.KeyEvent;

final class GameMenu {
    // From the game (SDL's COMMAND_USER): 1 the menu opened, 0 it closed; the training tools that are on; Open
    // the folder; Add a border; 1 the picture is in HDR, 0 no more
    static final int MESSAGE = 0x8000, TOOLS = MESSAGE + 2, GALLERY = MESSAGE + 3, BORDER = MESSAGE + 4,
                     HDR = MESSAGE + 5;
    private static final int HOLD = 80; // ms: the games look at their keys once for each picture
    final TouchPad pad;
    private final TouchPad.Keys keys;
    private boolean open;

    GameMenu(TouchPad pad, TouchPad.Keys keys) {
        this.pad = pad;
        this.keys = keys;
    }

    boolean told(int message, Object value) {
        if (!(value instanceof Integer))
            return false;
        switch (message) {
            case MESSAGE:
                open = (Integer) value != 0;
                pad.show(!open);
                return true;
            case TOOLS:
                pad.tools((Integer) value);
                return true;
            case GALLERY:
                Media.show((Activity) pad.getContext());
                return true;
            case BORDER:
                Media.askBorder((Activity) pad.getContext());
                return true;
            case HDR:
                ((Activity) pad.getContext())
                    .getWindow()
                    .setColorMode(
                        (Integer) value != 0 ? ActivityInfo.COLOR_MODE_HDR : ActivityInfo.COLOR_MODE_DEFAULT);
                return true;
        }
        return false;
    }

    boolean back(KeyEvent event) {
        if (event.getKeyCode() != KeyEvent.KEYCODE_BACK)
            return false;
        if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) {
            int key = open ? KeyEvent.KEYCODE_DEL : KeyEvent.KEYCODE_F1;
            keys.key(key, true);
            pad.postDelayed(() -> keys.key(key, false), HOLD);
        }
        return true;
    }
}
