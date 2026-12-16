package com.dimobox.hrrecomp;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.SystemClock;
import android.util.Log;
import java.io.*;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.BooleanSupplier;

/** AVI contains H.264 only. Original stereo tracks are in gui_movie.fsb. */
final class ClipSound implements AutoCloseable {
    private static volatile boolean background;
    static void setBackground(boolean paused) { background=paused; }
    private final File archive;
    private final String name;
    private final BooleanSupplier stopped;
    private final CountDownLatch firstFrame=new CountDownLatch(1);
    private volatile boolean closed;
    private volatile long videoStart;
    private AudioTrack track;
    private int rate,skipFrames;
    private native int render(byte[] packets,int rate,int frames);

    ClipSound(File archive,String name,BooleanSupplier stopped) {
        this.name=name;
        this.archive=archive;
        this.stopped=stopped;
        new Thread(this::stream,"HR movie soundtrack").start();
    }
    void start(long time) { videoStart=time; firstFrame.countDown(); }
    @Override public void close() { closed=true; firstFrame.countDown(); }

    private boolean done() { return closed || stopped.getAsBoolean(); }

    private void stream() {
        try {
            ClipBank bank=ClipBank.find(name);
            if(bank==null || done()) return;
            byte[] data=bank.read(archive);
            if(done()) return;
            rate=bank.rate;
            int samples=render(data,rate,bank.frames);
            Log.i("HRClipAudio", name+" stereo frames "+samples);
        } catch (IOException|RuntimeException|UnsatisfiedLinkError e) {
            Log.w("HRClipAudio","Movie soundtrack unavailable for "+name,e);
        } finally {
            if(track!=null) {
                try { track.pause(); track.flush(); } catch(IllegalStateException ignored) {}
                track.release();
            }
        }
    }

    // Only the audio worker owns track. A single native decoder serves one clip.
    private boolean write(short[] pcm,int size) {
        if(done()) return false;
        if(track==null) {
            int min=AudioTrack.getMinBufferSize(rate,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT);
            if(min<=0) return false;
            track=new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MOVIE).build())
                .setAudioFormat(new AudioFormat.Builder().setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                    .setEncoding(AudioFormat.ENCODING_PCM_16BIT).setSampleRate(rate).build())
                .setBufferSizeInBytes(Math.max(min,16384)).setTransferMode(AudioTrack.MODE_STREAM).build();
            track.setVolume(0.707f);
            try {
                while(!done() && !firstFrame.await(100,TimeUnit.MILLISECONDS)) {}
            } catch(InterruptedException e) { Thread.currentThread().interrupt(); return false; }
            if(done()) return false;
            skipFrames=(int)Math.min(10000000L,Math.max(0,SystemClock.elapsedRealtime()-videoStart)*rate/1000);
            track.play();
            Log.i("HRClipAudio","Playing "+name+" "+rate+" Hz, trim "+skipFrames);
        }
        // Keep the AVI clock when Android puts the activity in the background.
        if(background || done()) return false;
        int offset=2*Math.min(size/2,skipFrames);
        skipFrames-=offset/2;
        while(offset<size && !done()) {
            int n=track.write(pcm,offset,size-offset,AudioTrack.WRITE_BLOCKING);
            if(n<=0) return false;
            offset+=n;
        }
        return !done();
    }
}
