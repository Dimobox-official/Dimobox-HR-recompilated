package com.dimobox.hrrecomp;

import android.content.Context;
import android.graphics.SurfaceTexture;
import android.content.res.ColorStateList;
import android.util.Log;
import android.view.*;
import android.widget.FrameLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import java.io.*;
import java.nio.*;
import java.nio.channels.FileChannel;

final class LevelVideo implements TextureView.SurfaceTextureListener {
    private final ViewGroup parent;
    private final TextureView video;
    private final FrameLayout frame;
    private final String folder,path;
    private final ProgressBar loadingBar;
    private final TextView skipHint;
    private int fittedWidth;
    private volatile boolean done;
    private boolean completed;
    LevelVideo(Context c, ViewGroup parent, String folder, String path) {
        this.parent=parent;this.folder=folder;this.path=path;
        frame=new FrameLayout(c);
        frame.setBackgroundColor(0xff000000);
        video=new TextureView(c);
        loadingBar = new ProgressBar(c, null, android.R.attr.progressBarStyleHorizontal);
        loadingBar.setIndeterminate(true);
        loadingBar.setIndeterminateTintList(ColorStateList.valueOf(0xff54e2dd));
        loadingBar.setBackgroundColor(0xff0c3034);
        loadingBar.setContentDescription("Загрузка уровня");
        skipHint = new TextView(c);
        skipHint.setText("Коснись экрана, чтобы пропустить ролик");
        skipHint.setTextColor(0xffffffff);
        skipHint.setBackgroundColor(0xbb000000);
        skipHint.setGravity(Gravity.CENTER);
    }
    void start(){
        video.setSurfaceTextureListener(this);
        frame.addView(video, new FrameLayout.LayoutParams(0, 0, Gravity.CENTER));
        frame.addOnLayoutChangeListener((v, left, top, right, bottom, oldLeft, oldTop,
            oldRight, oldBottom) -> fitVideo(right - left, bottom - top));
        fitVideo(parent.getWidth(), parent.getHeight());
        float density = frame.getResources().getDisplayMetrics().density;
        frame.addView(skipHint, new FrameLayout.LayoutParams(
            -1, Math.round(44 * density), Gravity.BOTTOM));
        frame.addView(loadingBar, new FrameLayout.LayoutParams(
            -1, Math.round(4 * density), Gravity.BOTTOM));
        parent.addView(frame,new ViewGroup.LayoutParams(-1,-1));
    }
    private void fitVideo(int width, int height) {
        int fitted = Math.min(width, height * 16 / 9);
        if (fitted <= 0 || fitted == fittedWidth) return;
        fittedWidth = fitted;
        video.setLayoutParams(new FrameLayout.LayoutParams(fitted, fitted * 9 / 16, Gravity.CENTER));
    }
    boolean finished() { return done; }
    boolean completedNormally() { return done && completed; }
    void stop(){done=true;parent.removeView(frame);}
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture st){done=true;return true;}
    @Override public void onSurfaceTextureUpdated(SurfaceTexture st){}
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture st,int w,int h){}
    private void show(String name,Surface surface) throws Exception {
        LevelClips clip=LevelClips.find(name);
        if(clip==null||done)return;
        try(RandomAccessFile file=new RandomAccessFile(new File(folder,clip.archive),"r")){
            if(clip.offset+clip.size>file.length())throw new EOFException(name);
            ByteBuffer data=file.getChannel().map(FileChannel.MapMode.READ_ONLY,clip.offset,clip.size);
            if(data.getInt(0)!=0x52494646 || data.getInt(112)!=0x48323634)throw new IOException(name);
            AviVideo.play(data,surface,name,new File(folder,"pc_arch_level2.bin"),()->done);
        }
    }
    @Override public void onSurfaceTextureAvailable(SurfaceTexture st,int w,int h){
        final Surface surface=new Surface(st);
        new Thread(()->{
            try{
                if(path.endsWith("/before_dlc1_crusher"))
                    show(path.substring(0,path.lastIndexOf('/')+1)+"outro",surface);
                show(path,surface);
                completed = !done;
            }catch(Exception e){if(!done)Log.w("HRIntro","Skipping "+path,e);}
            finally{surface.release();done=true;}
        },"HR level video").start();
    }
}
