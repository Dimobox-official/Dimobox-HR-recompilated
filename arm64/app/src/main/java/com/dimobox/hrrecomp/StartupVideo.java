package com.dimobox.hrrecomp;

import android.content.Context;
import android.graphics.SurfaceTexture;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.widget.FrameLayout;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.util.Locale;

final class StartupVideo extends FrameLayout implements TextureView.SurfaceTextureListener {
    private static final int[] OFF={513566540,168277083,516366664};
    private static final int[] SIZE={2800124,1468584,1082702};
    private static final String[] SHA={
        "b75f880ee3cdb806331104048056eb4f1fd5426e5fa75b1ac7201a7d5d6382ea",
        "e7b5453f790d9eb635a489da17098db2dd4f5f47af133621708440d5b14e32b0",
        "58bc5ccc056bf759e12e30654ec67e87b096ae83de480e455a7ceae8c222f2e3"};

    private final TextureView video;
    private final File archive;
    private final Runnable finished;
    private volatile boolean cancelled;
    private boolean started;

    StartupVideo(Context context, String folder, Runnable finished) {
        super(context);
        archive = new File(folder, "pc_arch_level2.bin");
        this.finished = finished;
        setBackgroundColor(0xff000000);
        video = new TextureView(context);
        video.setSurfaceTextureListener(this);
        addView(video, new LayoutParams(0, 0, Gravity.CENTER));
    }

    @Override protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        super.onSizeChanged(width, height, oldWidth, oldHeight);
        int fittedWidth = Math.min(width, height * 16 / 9);
        if (fittedWidth > 0) {
            video.setLayoutParams(new LayoutParams(fittedWidth, fittedWidth * 9 / 16, Gravity.CENTER));
        }
    }

    void cancel() {
        cancelled = true;
    }

    @Override public void onSurfaceTextureAvailable(SurfaceTexture texture, int width, int height) {
        if (started || cancelled) return;
        started = true;
        Surface surface = new Surface(texture);
        new Thread(() -> {
            try (RandomAccessFile file = new RandomAccessFile(archive, "r")) {
                MessageDigest digest = MessageDigest.getInstance("SHA-256");
                for (int i = 0; i < OFF.length && !cancelled; i++) {
                    byte[] data = new byte[SIZE[i]];
                    file.seek(OFF[i]);
                    file.readFully(data);
                    String sha = String.format(Locale.ROOT, "%064x",
                        new java.math.BigInteger(1, digest.digest(data)));
                    if (!SHA[i].equals(sha)) throw new IOException("Unexpected startup clip " + i);
                    AviVideo.play(ByteBuffer.wrap(data), surface, Integer.toString(i), archive, () -> cancelled);
                }
            } catch (Exception error) {
                if (!cancelled) Log.w("HRIntro", "Skipping remaining startup clips", error);
            } finally {
                surface.release();
                if (!cancelled) post(finished);
            }
        }, "HR startup video").start();
    }

    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture texture) {
        if (!cancelled) {
            cancelled = true;
            post(finished);
        }
        return true;
    }

    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture texture, int width, int height) {}
    @Override public void onSurfaceTextureUpdated(SurfaceTexture texture) {}
}
