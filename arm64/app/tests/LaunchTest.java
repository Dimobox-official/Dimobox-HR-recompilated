package com.dimobox.hrrecomp;

import java.io.*;
import java.nio.file.*;
import java.util.*;

/** No Android stubs, device, graphics driver, PE execution or script execution. */
public final class LaunchTest {
    private static int checked;
    static void expect(boolean result, String name) {
        if (!result) throw new AssertionError(name);
        checked++;
    }
    static void testMenu() {
        int w = 3392, h = 2400; // landscape tablet
        MenuInput first = new MenuInput(false,16);
        expect(!first.expectsKey(12) && !first.expectsKey(8), "native menu has no title pulse");
        expect(first.begin(8,3,w/2,h/2,w,h)==MenuInput.Action.MOVE &&
            first.update(8,3,w/2,h/2,w,h,true)==MenuInput.Action.CLICK, "first tap selects a menu item");
        MenuInput p = new MenuInput(false, 16);
        expect(!MenuInput.menu(-1) && !MenuInput.menu(0), "uninitialized SDL");
        expect(MenuInput.menu(8) && MenuInput.menu(12), "main menu with and without pause");
        expect(MenuInput.sameMenu(8,12) && MenuInput.sameMenu(12,8), "keep title gesture during startup");
        expect(!MenuInput.sameMenu(8,36) && !MenuInput.sameMenu(36,33)
                && !MenuInput.sameMenu(8,16), "reject delayed clicks after a scene change");
        expect(MenuInput.menu(36) && !MenuInput.menu(33) && MenuInput.playing(33), "pause vs gameplay");
        expect(!MenuInput.menu(16) && !MenuInput.menu(80), "loader and clip");
        expect(p.begin(34, 4, 1500, 2110, w, h) == MenuInput.Action.NONE, "waiting prompt has no mouse");
        expect(p.update(34, 4, 1501, 2120, w, h, true) == MenuInput.Action.CONTINUE, "real prompt still accepts enter");
        expect(!p.expectsKey(8) && p.expectsKey(34), "main menu and loader are distinct");
        for (boolean fill : new boolean[]{true, false}) {
            int vw = MenuInput.viewportWidth(w, h, fill), vh = MenuInput.viewportHeight(w, h, fill);
            expect(vw == 3392 && vh == (fill ? 2400 : 1908), "correct SDL bounds");
            int left = (w - vw) / 2, top = (h - vh) / 2;
            expect(p.begin(8, 7, w/2 - left, h/2 - top, vw, vh) == MenuInput.Action.MOVE
                && p.x() == 5000 && p.y() == 5000, "window centre relative to surface");
            float fingerY = top + vh * 280f / 720f; // New game, 1280x720 test capture
            expect(p.update(8, 7, w/2 - left, fingerY - top, vw, vh, false) == MenuInput.Action.MOVE,
                "direct cursor follows the finger");
            expect(p.update(8, 7, w/2 - left, fingerY - top, vw, vh, true) == MenuInput.Action.CLICK
                && p.x() == 5000 && p.y() == 3889, "selection after more than touch slop");
            expect(p.update(8, 7, 0, 0, vw, vh, true) == MenuInput.Action.NONE, "no second click");
            expect(p.begin(8, 8, 12, -1, vw, vh) == MenuInput.Action.NONE, "outside surface");
            expect(p.begin(8, 9, vw-.01f, vh-.01f, vw, vh) == MenuInput.Action.MOVE
                && p.x() == 9999 && p.y() == 9999, "last pixel inside client");
            p.cancel();
            expect(p.update(8, 9, 0, 0, vw, vh, true) == MenuInput.Action.NONE, "multi-touch cancel");
        }
        expect(MenuInput.viewportWidth(2400, 1080, false) == 1920
            && MenuInput.viewportHeight(2400, 1080, false) == 1080, "wide phone side bars");
        expect(p.begin(8, 1, 0, 0, 0, 0) == MenuInput.Action.NONE, "before measure");
        p.begin(8, 3, 10, 10, w, h);
        expect(p.update(33, 3, 10, 10, w, h, true) == MenuInput.Action.NONE, "no tap leaks into gameplay");
        p = new MenuInput(true, 16);
        expect(!p.expectsKey(36) && !p.expectsKey(8), "pause and return to menu after level");
        p.begin(36, 1, 100, 100, w, h);
        expect(p.update(36, 1, 101, 102, w, h, true) == MenuInput.Action.CLICK
            && p.x() == 5000 && p.y() == 5000, "trackpad tap at cursor");
        p.begin(36, 1, 100, 100, w, h);
        expect(p.update(36, 1, 948, 700, w, h, false) == MenuInput.Action.MOVE
            && p.x() == 7500 && p.y() == 7500, "relative mode");
        expect(p.update(36, 1, 948, 700, w, h, true) != MenuInput.Action.CLICK, "drag does not activate");
        expect(MenuInput.WARP == 263 && MenuInput.LEFT == 264 && MenuInput.HOVER_MS == 120
            && MenuInput.HOLD_MS == 120, "same input and timing as private SDL check");
    }
    static void testLevelSkip() {
        // Simulated slow load with 13 seconds until the actual paused prompt (20), then gameplay (33).
        int workerAt = 28755, promptAt = workerAt + 13000;
        LevelSkip skip = new LevelSkip();
        skip.request(20);
        int probes = 0, premature = 0;
        for (int time=0; time<workerAt; time+=50) if (skip.tick(20,time,true)) probes++;
        expect(probes == 3 && skip.pending(), "fallback budget exhausted before worker, request retained");
        for (int time=workerAt; time<promptAt; time+=50) if (skip.tick(80,time,true)) premature++;
        expect(premature == 0 && skip.pending(), "no Enter in 13-second worker phase");
        expect(!skip.tick(20,promptAt,true) && !skip.tick(20,promptAt+99,true), "wait for stable prompt");
        expect(skip.tick(20,promptAt+100,true), "first Enter after 80 even without another tap");
        expect(!skip.tick(20,promptAt+1349,true) && skip.tick(20,promptAt+1350,true), "retry debounce");
        expect(skip.tick(20,promptAt+2600,true) && !skip.tick(20,promptAt+12000,true), "three attempts maximum");
        expect(!skip.tick(33,promptAt+12500,true) && !skip.pending(), "world entry clears request");

        skip.tick(20,0,true);
        skip.tick(80,workerAt,true);
        skip.request(80); // first tap 2914 ms after entering 80 in checks/live12.txt
        expect(!skip.tick(80,workerAt+2914,true) && !skip.tick(80,promptAt-1,true), "tap in 80 gets queued");
        expect(!skip.tick(20,promptAt,true) && skip.tick(20,promptAt+300,true), "single late tap suffices");
        expect(!skip.tick(33,promptAt+350,true) && !skip.tick(20,promptAt+5000,true), "no retry in a new level");
        skip.request(80);
        expect(!skip.tick(20,0,true) && !skip.tick(20,300,false), "focus loss suppresses Enter");
        expect(!skip.tick(20,5000,true) && !skip.tick(20,5099,true) && skip.tick(20,5100,true),
            "wait again after focus returns");
        for (int blocked : new int[]{-1,0,8,12,24,33,36,48}) {
            skip.request(80);
            skip.tick(20,0,true);
            expect(!skip.tick(blocked,300,true) && !skip.pending(), "no Enter after loader exit " + blocked);
        }
        skip.request(20);
        expect(!skip.tick(20,0,true) && !skip.tick(20,2999,true) && skip.tick(20,3000,true),
            "load with no clip or worker marker");
        skip.clear();
        skip.request(18);
        expect(!skip.tick(18,0,true) && skip.tick(18,300,true), "explicit native WAITING_FOR_KEY");
        skip.clear();
        skip.tick(80,0,true);
        skip.tick(20,13000,true);
        expect(!skip.tick(20,14000,true), "playing clip is not interrupted automatically");
        skip.request(20); // normal end, not a second finger gesture
        expect(skip.tick(20,14050,true), "natural playback end after stable prompt");
    }

    static void testProfiles() {
        expect(EngineLaunch.preferSmooth60("SM8550-AB","unknown") &&
           EngineLaunch.preferSmooth60("SM8550","unknown") &&
           EngineLaunch.preferSmooth60("Snapdragon 8 Gen 2","unknown") &&
           EngineLaunch.preferSmooth60(null,"23113RKC6G") &&
           EngineLaunch.preferSmooth60("unknown","POCO F6 Pro"),"SM8550 and POCO aliases");
        expect(!EngineLaunch.preferSmooth60("SM8850P","other tablet") &&
           !EngineLaunch.preferSmooth60("SM85500","POCO F6") &&
           !EngineLaunch.preferSmooth60(null,null),"other and unknown devices");
        expect("540".equals(EngineLaunch.scenePreset(true,"0")) &&
           "480".equals(EngineLaunch.scenePreset(true,"480")) &&
           "900".equals(EngineLaunch.scenePreset(false,"900")),"60 FPS preset preserves manual choice");
        for(int[] size:new int[][]{{3200,1440},{3392,2400},{1920,1080},{1280,720},{2560,1600},{2400,1080},
                {2340,1080},{2048,1536},{1860,1728},{2520,1080},{1920,1200},{1280,800},{960,540},{854,480},{2160,1080},{2208,1768}}) {
            for (String preset:new String[]{"480","540","720","900","1080","0"}) {
                EngineLaunch.Mode m=EngineLaunch.mode(size[0],size[1],preset);
                int want="0".equals(preset)?size[1]:Integer.parseInt(preset);
                String label=Arrays.toString(size)+" "+preset;
                expect(m.width>=1024 && m.height>=600 && m.scale>=40 && m.scale<=100,label+" supported mode");
                expect(m.sceneHeight()==want,label+" scene height");
                expect(Math.abs(m.width-(double)m.height*size[0]/size[1])<=.501,label+" camera aspect");
                expect(Math.abs(m.sceneWidth()-(double)want*size[0]/size[1])<=2.1,label+" render aspect");
                if ("0".equals(preset) && size[0]>=1024 && size[1]>=600)
                    expect(m.width==size[0] && m.height==size[1] && m.scale==100,label+" native");
            }
        }
    }

    public static void main(String[] args) {
        testMenu();
        testLevelSkip();
        testProfiles();
        System.out.println("Menu, loading, resolution and device profile checks passed: " + checked);
    }
}
