package com.dimobox.hrrecomp;

import android.app.Activity;
import android.content.Intent;
import android.util.Log;
import java.io.*;
import java.nio.file.*;
import java.util.function.Consumer;

/** Compiled into the debuggable variant only. No path or command line from the caller. */
final class DeviceTest {
    static void start(Activity a, Consumer<File> launch) {
        String request = a.getIntent().getStringExtra("hr_test");
        if (!"check".equals(request) && !"game".equals(request) && !"offscreen".equals(request)) return;
        File external = a.getExternalFilesDir(null);
        if (external == null) { Log.e("HRDeviceTest","External app directory unavailable"); return; }
        File imported = new File(a.getFilesDir(),"hr-import-arm64");
        File dir = new File(imported,".ready").isFile() ? imported : new File(external,"game");
        new Thread(()->{
            try {
                if (!Files.isDirectory(dir.toPath(),LinkOption.NOFOLLOW_LINKS) ||
                    !Files.isRegularFile(dir.toPath().resolve("hr.Win32.exe"),LinkOption.NOFOLLOW_LINKS))
                    throw new IOException("Missing game/hr.Win32.exe");
                String problem = GameFiles.verifyExe(dir);
                if (problem!=null) throw new IOException(problem);
                if (!"check".equals(request) && !GameFiles.missingCoreArchives(dir).isEmpty())
                    throw new IOException("Missing campaign files "+GameFiles.missingCoreArchives(dir));
                if (dir.equals(imported) && !a.getSharedPreferences("hrrecomp",Activity.MODE_PRIVATE)
                        .edit().putString("gameDir",dir.getAbsolutePath()).commit())
                    throw new IOException("Cannot select imported files");
                a.runOnUiThread(()->{
                    if(a.isFinishing() || a.isDestroyed()) return;
                    Log.i("HRDeviceTest","Validated "+request+" in "+dir);
                    if (!"game".equals(request)) {
                        Intent intent = new Intent(a,"check".equals(request) ? RuntimeCheckActivity.class : Offscreen.class);
                        intent.putExtra(RuntimeCheckActivity.GAME_DIR,dir.getAbsolutePath());
                        a.startActivity(intent);
                    } else launch.accept(dir);
                });
            } catch (IOException | SecurityException e) { Log.e("HRDeviceTest","Validation failed",e); }
        },"ARM64 device check").start();
    }
}
