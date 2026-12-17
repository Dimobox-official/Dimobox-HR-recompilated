package com.dimobox.hrrecomp;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

/** Java-only launch contract shared by the SDL activity and host-side tests. */
final class EngineLaunch {
    static final String VERSION = "1.3.12-arm64";
    static boolean preferSmooth60(String soc, String deviceModel) {
        String chip=(soc==null?"":soc.trim().toUpperCase(Locale.ROOT));
        String model=(deviceModel==null?"":deviceModel.trim().toUpperCase(Locale.ROOT));
        return chip.matches("(?:QUALCOMM[ -]+)?SM8550(?:[- ].*)?")
            || chip.matches("(?:QUALCOMM[ -]+)?SNAPDRAGON 8 GEN 2(?: .*)?")
            || model.equals("23113RKC6G") || model.equals("POCO F6 PRO");
    }
    static String scenePreset(boolean smooth,String saved) {
        if(!smooth || "480".equals(saved))return saved;
        return "540";
    }
    static String[] libraries() {
        // SDLActivity resolves SDL_main in the final library of this list.
        return new String[]{"SDL2","dxvk_dxgi","dxvk_d3d11","hr_runtime_check","hr_dxvk_check"};
    }
    static String[] arguments(String game, File internal, boolean probe) {
        if (game == null) return new String[0];
        if (!new File(game).isAbsolute()) throw new IllegalArgumentException("Expected an absolute game path");
        return new String[]{game, new File(internal, probe ? "entry-probe" : "game-data").getAbsolutePath()};
    }
    // The camera uses H/W of the logical mode. Its scaled scene may be
    // smaller, while HUD, touch and the display must share one aspect ratio.
    static final class Mode {
        final int width,height,scale;
        Mode(int w,int h,int p) { width=w; height=h; scale=p; }
        int sceneWidth() { return (int)(width*(scale*.01f)); }
        int sceneHeight() { return (int)(height*(scale*.01f)); }
    }
    static Mode mode(int surfaceW, int surfaceH, String height) {
        if (surfaceW<=0 || surfaceH<=0) { surfaceW=1280; surfaceH=720; }
        int wanted;
        switch(height) {
            case "0": wanted=surfaceH; break;
            case "480": case "540": case "720": case "900": case "1080":
                wanted=Integer.parseInt(height); break;
            default: wanted=720;
        }
        // DXGI enumeration in the translated engine drops widths below 1024.
        // Match the exact single-precision scale and truncation in sub_008B4DE0.
        double aspect=(double)surfaceW/surfaceH;
        int target=Math.max(Math.max(240,(int)Math.ceil(410/aspect)),wanted);
        int targetW=(int)Math.round(target*aspect);
        Mode best=null;
        double cost=Double.MAX_VALUE;
        for (int p=100;p>=40;--p) {
            float mul=p*.01f;
            int first=(int)Math.floor(target/(double)mul);
            for (int h=first;h<=first+3;h++) {
                if (h<600 || (int)(h*mul)!=target) continue;
                int w=(int)Math.round(aspect*h);
                if (w<1024 || w>8192 || h>8192) continue;
                int err=Math.abs((int)(w*mul)-targetW);
                double score=err*3 + Math.abs(w-aspect*h) + (100-p)*.08 + ((w|h)&1)*.25;
                if (score<cost) { best=new Mode(w,h,p); cost=score; }
            }
        }
        if (best!=null) return best;
        int h=Math.max(600,(int)Math.ceil(1024/aspect));
        return new Mode(Math.max(1024,(int)Math.round(h*aspect)),h,100);
    }
    static Map<String,String> environment(File files, String hud, String args, String height) {
        return environment(files,hud,args,height,1280,720);
    }
    static Map<String,String> environment(File files,String hud,String args,String height,int widthPx,int heightPx) {
        Map<String,String> env = new LinkedHashMap<>();
        env.put("DXVK_CONFIG_FILE",new File(files,"dxvk.conf").getAbsolutePath());
        env.put("DXVK_LOG_PATH",files.getAbsolutePath());
        env.put("DXVK_STATE_CACHE_PATH",files.getAbsolutePath());
        env.put("DXVK_HUD",hud);
        Mode mode=mode(widthPx,heightPx,height);
        env.put("HR_RENDER_WIDTH",Integer.toString(mode.width));
        env.put("HR_RENDER_HEIGHT",Integer.toString(mode.height));
        env.put("HR_SCENE_SCALE",Integer.toString(mode.scale));
        if (!args.isEmpty())
            env.put("VOID_COMMAND_LINE","\"C:\\Games\\Hard Reset Redux\\hr.Win32.exe\" " + args);
        return env;
    }
}
