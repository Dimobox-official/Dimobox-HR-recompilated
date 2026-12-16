package com.dimobox.hrrecomp;

import static com.dimobox.hrrecomp.MenuInput.*;

/** UI-thread gate for the native "Press any key" screen. Survives removal of the video view. */
final class LevelSkip {
    private static final int AFTER_WORKER_MS = 100, STABLE_MS = 300, RETRY_MS = 1250, MAX_ATTEMPTS = 3;
    private boolean requested, sawWorker, sawPrompt;
    private long readyAt=-1, lastPulse=-1;
    private int attempts;

    void clear() {
        requested=sawWorker=sawPrompt=false;
        readyAt=lastPulse=-1;
        attempts=0;
    }

    static boolean loading(int state) {
        return state>=0 && (state&LOADING)!=0 && (state&(PLAYING|MAIN_MENU|LEVEL_READY))==0;
    }

    boolean pending() { return requested; }

    void request(int state) {
        if (!loading(state)) { clear(); return; }
        observe(state);
        // A later manual retry is allowed. Repeated taps during an outstanding
        // request never create parallel timers or shorten the retry interval.
        if (attempts >= MAX_ATTEMPTS) attempts=0;
        requested=true;
    }

    private void observe(int state) {
        boolean worker=(state & LOADER_FINISHED)!=0, prompt=(state & WAITING_FOR_KEY)!=0;
        if ((worker && !sawWorker) || (prompt && !sawPrompt)) {
            // 20 appears both before and after the long 80 phase. Earlier
            // fallback attempts must never exhaust the real prompt's budget.
            attempts=0;
            readyAt=lastPulse=-1;
        }
        sawWorker |= worker;
        sawPrompt |= prompt;
    }

    void lostFocus() { readyAt=-1; }

    boolean tick(int state,long now,boolean focused) {
        if (!loading(state)) { clear(); return false; }
        observe(state);
        boolean prompt=(state & WAITING_FOR_KEY)!=0;
        if (!focused || (state & LOADER_FINISHED)!=0 || (!prompt && (state & PAUSED)==0)) {
            readyAt=-1;
            return false;
        }
        if (readyAt<0) readyAt=now;
        if (!requested || attempts>=MAX_ATTEMPTS) return false;
        // Loads without a video can lack both the worker marker and an
        // explicit WAITING_FOR_KEY bit. Only then allow a slower fallback.
        long delay=sawWorker ? AFTER_WORKER_MS : (prompt ? STABLE_MS : 3000);
        if (now-readyAt<delay || (lastPulse>=0 && now-lastPulse<RETRY_MS)) return false;
        lastPulse=now;
        attempts++;
        return true;
    }
}
