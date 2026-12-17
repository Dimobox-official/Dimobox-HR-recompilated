package com.dimobox.hrrecomp;

import android.app.Activity;
import android.content.SharedPreferences;
import android.os.Build;
import android.util.Log;
import android.view.Display;
import android.view.Surface;
import android.view.Window;
import android.view.WindowManager;

/** The display request belongs to this game window only. Android may decline it. */
final class GameRefresh {
    private static float supported(Activity activity, int ceiling) {
        Display d=activity.getWindowManager().getDefaultDisplay();
        Display.Mode current=d.getMode();
        float best=0;
        for (Display.Mode mode : d.getSupportedModes()) {
            if (mode.getPhysicalWidth()!=current.getPhysicalWidth()
                    || mode.getPhysicalHeight()!=current.getPhysicalHeight()) continue;
            float hz=mode.getRefreshRate();
            if (hz<=ceiling+0.5f && hz>best) best=hz;
        }
        return best;
    }
    static boolean smoothDefault() {
        return EngineLaunch.preferSmooth60(Build.VERSION.SDK_INT>=31 ? Build.SOC_MODEL : "",Build.MODEL);
    }
    static boolean smooth(SharedPreferences prefs) {
        return prefs.getBoolean("smooth60",smoothDefault());
    }
    static String height(SharedPreferences prefs) {
        return EngineLaunch.scenePreset(smooth(prefs),prefs.getString("height","720"));
    }
    static String defaultLimit(Activity activity) {
        return supported(activity,120)>=119.5f?"120":"60";
    }
    static int limit(Activity activity, SharedPreferences prefs) {
        if(smooth(prefs))return 60;
        String value=prefs.getString("fps",null);
        if (value==null) value=defaultLimit(activity);
        switch (value) {
        case "0": case "30": case "45": case "60": case "90": case "120":
            return Integer.parseInt(value);
        default: return 60;
        }
    }
    static void request(Activity activity, Surface surface, int target) {
        if (target<60 || surface==null || !surface.isValid()) return;
        float rate=supported(activity,target);
        if (rate<(target==60?59.5f:89.5f)) return;
        Window window=activity.getWindow();
        WindowManager.LayoutParams lp=window.getAttributes();
        Display display=activity.getWindowManager().getDefaultDisplay();
        Display.Mode current=display.getMode();
        int id=0;
        for(Display.Mode mode:display.getSupportedModes()) {
            if(mode.getPhysicalWidth()==current.getPhysicalWidth() &&
               mode.getPhysicalHeight()==current.getPhysicalHeight() &&
               Math.abs(mode.getRefreshRate()-rate)<.1f) {
                id=mode.getModeId();
                if(id==current.getModeId()) break;
            }
        }
        if(Math.abs(lp.preferredRefreshRate-rate)>.1f || lp.preferredDisplayModeId!=id) {
            lp.preferredDisplayModeId=id;
            lp.preferredRefreshRate=rate;
            window.setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT>=30) {
            try {
                surface.setFrameRate(rate,Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            } catch (IllegalArgumentException | IllegalStateException unsupported) {
                Log.w("HRControls","Display did not accept refresh request",unsupported);
            }
        }
        Log.i("HRControls","fps cap="+target+" refresh request="+rate+
                " display="+activity.getWindowManager().getDefaultDisplay().getRefreshRate());
    }
}
