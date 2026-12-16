package com.dimobox.hrrecomp;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.PixelFormat;
import android.media.Image;
import android.media.ImageReader;
import android.os.*;
import android.util.Log;
import android.view.Surface;
import android.view.View;
import java.io.*;
import java.util.Map;
import java.nio.file.Files;
import java.nio.charset.StandardCharsets;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

/** Instrumented SDL render target. Only app-owned Vulkan frames enter this queue. */
public final class Offscreen extends SDLActivity {
    private static final String TAG = "HRDeviceTest";
    private static final int WIDTH=1280, HEIGHT=720;
    private ImageReader sink;
    private int frames;
    private long next;
    @Override protected String[] getLibraries() { return EngineLaunch.libraries(); }
    @Override protected SDLSurface createSDLSurface(Context c) {
        return new SDLSurface(c) {
            @Override public Surface getNativeSurface() { return sink.getSurface(); }
        };
    }
    private void read(ImageReader source) {
        try (Image img=source.acquireLatestImage()) {
            if (img==null) return;
            ++frames;
            long time=SystemClock.elapsedRealtime();
            if (time<next) return;
            next=time+3500;
            Image.Plane p=img.getPlanes()[0];
            if(p.getPixelStride()!=4) throw new IOException("Unexpected pixel layout");
            int stride=p.getRowStride()/4;
            Bitmap padded=Bitmap.createBitmap(stride,img.getHeight(),Bitmap.Config.ARGB_8888);
            // The swap chain supplies XRGB, where unused alpha may be zero.
            padded.setHasAlpha(false);
            padded.copyPixelsFromBuffer(p.getBuffer());
            Bitmap bmp=Bitmap.createBitmap(padded,0,0,img.getWidth(),img.getHeight());
            File tmp=new File(getFilesDir(),"frame.tmp");
            try (FileOutputStream stream=new FileOutputStream(tmp)) {
                if(!bmp.compress(Bitmap.CompressFormat.PNG,100,stream)) throw new IOException("PNG write failed");
            }
            if (!tmp.renameTo(new File(getFilesDir(),"frame.png"))) throw new IOException("Frame rename failed");
            if(padded!=bmp) padded.recycle();
            bmp.recycle();
            Log.i(TAG,"App-only surface frames="+frames+" t="+time);
        } catch (Exception e) { Log.e(TAG,"Frame capture failed",e); }
    }
    @Override protected void onCreate(Bundle state) {
        sink=ImageReader.newInstance(WIDTH,HEIGHT,PixelFormat.RGBA_8888,3);
        super.onCreate(state);
        if(mBrokenLibraries) { Log.e(TAG,"Cannot load libraries");return; }
        mSurface.setVisibility(View.GONE);
        HandlerThread thread=new HandlerThread("Read game pixels");
        thread.start();
        sink.setOnImageAvailableListener(this::read,new Handler(thread.getLooper()));
        File root=getFilesDir();
        String game=getIntent().getStringExtra(RuntimeCheckActivity.GAME_DIR);
        String[] argv=EngineLaunch.arguments(game,root,true);
        try {
            File dir=new File(argv[1]);
            if(!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Probe directory");
            GameFiles.configureOffline(dir,true);
            String conf="dxgi.maxFrameRate = 0\ndxgi.syncInterval = -1\nd3d11.disableMsaa = True\nd3d11.constantBufferRangeCheck = True\n";
            Files.write(new File(root,"dxvk.conf").toPath(),conf.getBytes(StandardCharsets.UTF_8));
            for (Map.Entry<String,String> pair : EngineLaunch.environment(root,"fps","-nostartupmovies","720").entrySet())
                android.system.Os.setenv(pair.getKey(),pair.getValue(),true);
            android.system.Os.setenv("HR_WINDOW_GAMMA","160",true);
            android.system.Os.setenv("HR_FRAME_LIMIT","30",true);
        } catch(Exception e) {Log.e(TAG,"Cannot prepare private render test",e);return;}
        onNativeSurfaceCreated();
        nativeSetScreenResolution(WIDTH,HEIGHT,WIDTH,HEIGHT,60f);
        onNativeResize();
        onNativeSurfaceChanged();
        new Thread(()->{
            Log.i(TAG,"Starting private SDL render test");
            int rc=nativeRunMain(getMainSharedObject(),getMainFunction(),argv);
            Log.i(TAG,"SDL test returned "+rc);
        },"SDLThread").start();
        Handler ui=new Handler(Looper.getMainLooper());
        ui.postDelayed(()->{ nativeResume();nativeFocusChanged(true); },600);
        File command=new File(root,"menu-test.txt");
        ui.postDelayed(new Runnable() {
            public void run() {
                if(command.isFile()) {
                    try {
                        String[] parts=new String(Files.readAllBytes(command.toPath()),StandardCharsets.US_ASCII).trim().split(",");
                        Files.delete(command.toPath());
                        if (parts.length==2) {
                            int x=Integer.parseInt(parts[0]),y=Integer.parseInt(parts[1]);
                            if(x>=0 && x<=10000 && y>=0 && y<=10000) {
                                DxvkCheckActivity.input(263,x,y);
                                ui.postDelayed(()->DxvkCheckActivity.input(264,1,0),120);
                                ui.postDelayed(()->DxvkCheckActivity.input(264,0,0),240);
                            }
                        } else {
                            int key=Integer.parseInt(parts[0]);
                            if(key==13 || key==27 || key==32 || (key>=37 && key<=40)) {
                                DxvkCheckActivity.input(key,1,0);
                                ui.postDelayed(()->DxvkCheckActivity.input(key,0,0),130);
                            }
                        }
                    } catch(Exception e) {Log.e(TAG,"Invalid menu test",e);}
                }
                ui.postDelayed(this,250);
            }
        },1000);
        ui.postDelayed(()->{ Log.i(TAG,"Stopping private render test");nativeSendQuit(); },360000);
    }
}
