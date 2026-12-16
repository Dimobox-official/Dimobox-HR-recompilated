package com.dimobox.hrrecomp;

/** One finger, in local Surface coordinates. No Android classes or display-density assumptions. */
final class MenuInput {
    // Must match the snapshots exported by runtime/src/subscriptions.c.
    static final int PLAYING = 1, WAITING_FOR_KEY = 2, PAUSED = 4, MAIN_MENU = 8,
        LOADING = 16, LEVEL_READY = 32, LOADER_FINISHED = 64;
    static final int WARP = 263, LEFT = 264, ENTER = 13, ESCAPE = 27;
    static final int HOVER_MS = 120, HOLD_MS = 120;
    enum Action { NONE, MOVE, CLICK, CONTINUE }

    static int viewportWidth(int w, int h, boolean stretch) {
        return stretch ? w : Math.min(w, h * 16 / 9);
    }

    static int viewportHeight(int w, int h, boolean stretch) {
        return stretch ? h : viewportWidth(w, h, false) * 9 / 16;
    }

    static boolean playing(int state) { return state >= 0 && (state & PLAYING) != 0; }
    static boolean menu(int state) {
        if (state < 0 || playing(state)) return false;
        if ((state & MAIN_MENU) != 0) return true;
        return (state & LOADING) == 0 && (state & (WAITING_FOR_KEY | PAUSED | LEVEL_READY)) != 0;
    }

    static boolean sameMenu(int before, int now) {
        // MAIN_MENU can toggle PAUSED while the title is still on screen.
        return menu(before) && menu(now) && (before == now
            || ((before & MAIN_MENU) != 0 && (before ^ now) == PAUSED));
    }

    private final boolean trackpad;
    private final float slop;
    private boolean title = true, moved;
    private int id = -1;
    private float startX, startY, lastX, lastY;
    private float cursorX = .5f, cursorY = .5f;

    MenuInput(boolean trackpad, float slop) {
        this.trackpad = trackpad;
        this.slop = slop;
    }

    void sceneChanged(int state) {
        if (playing(state) || (state >= 0 && (state & LEVEL_READY) != 0)) title = false;
    }

    private long titleReady=-1;
    boolean openTitle(int state, long now, boolean foreground) {
        // Wait for the first unpaused menu. Never synthesize a click in
        // a submenu, during a level transition or after a manual key.
        if (!foreground || !title || state != MAIN_MENU || id>=0) {
            titleReady=-1;
            return false;
        }
        if (titleReady<0) titleReady=now;
        // The unpause event precedes the interactive title by the last
        // part of the menu animation. A key sent during that phase is lost.
        if (now-titleReady<3100) return false;
        keySent(state);
        return true;
    }

    boolean expectsKey(int state) {
        // The title and the main menu both report MAIN_MENU. WAITING_FOR_KEY is
        // used by the level loader and is not set on the initial title screen.
        return state >= 0 && ((state & WAITING_FOR_KEY) != 0 || (title && (state & MAIN_MENU) != 0));
    }

    void keySent(int state) {
        if (state >= 0 && (state & MAIN_MENU) != 0) title = false;
    }

    boolean relative() { return trackpad; }
    int finger() { return id; }
    void cancel() { id = -1; }

    // The JNI bridge already adds the guest HWND origin and scales to its client size.
    private static int normalized(float p) { return Math.min(9999, Math.round(10000f * p)); }
    int x() { return normalized(cursorX); }
    int y() { return normalized(cursorY); }

    private static boolean inside(float x, float y, int w, int h) {
        return x >= 0 && y >= 0 && x < w && y < h;
    }

    Action begin(int state, int pointer, float x, float y, int w, int h) {
        cancel();
        if (!menu(state) || !inside(x, y, w, h)) return Action.NONE;
        id = pointer;
        startX = lastX = x;
        startY = lastY = y;
        moved = false;
        if (trackpad || expectsKey(state)) return Action.NONE;
        cursorX = x / w;
        cursorY = y / h;
        return Action.MOVE;
    }

    Action update(int state, int pointer, float x, float y, int w, int h, boolean up) {
        if (id < 0 || pointer != id) return Action.NONE;
        if (up) cancel();
        if (!menu(state) || !inside(x, y, w, h)) {
            cancel();
            return Action.NONE;
        }
        if (expectsKey(state)) return up ? Action.CONTINUE : Action.NONE;
        if (trackpad) {
            moved |= Math.hypot(x - startX, y - startY) > slop;
            if (!moved) return up ? Action.CLICK : Action.NONE;
            cursorX = Math.max(0, Math.min(1, cursorX + (x - lastX) / w));
            cursorY = Math.max(0, Math.min(1, cursorY + (y - lastY) / h));
            lastX = x;
            lastY = y;
            return Action.MOVE;
        }
        // Ordinary finger drift is not a request to cancel a direct tap. Follow
        // the finger, then select the item under the tip on release.
        cursorX = x / w;
        cursorY = y / h;
        return up ? Action.CLICK : Action.MOVE;
    }
}
