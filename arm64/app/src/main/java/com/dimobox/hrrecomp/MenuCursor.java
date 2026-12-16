package com.dimobox.hrrecomp;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;
import java.io.ByteArrayInputStream;
import java.io.DataInputStream;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.zip.InflaterInputStream;

final class MenuCursor extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path arrow = new Path();
    private final RectF bitmapBounds = new RectF(0, 0, 32, 32);
    private Bitmap original;
    // Entry data for textures/system/cursor.dds in the supported Redux archive.
    private static final long CURSOR_OFFSET = 3815396002L;
    private static final int CURSOR_PACKED_SIZE = 966;
    private final float scale;
    private int x, y;
    private boolean shown;
    private final Runnable hide = this::clearPointer;

    MenuCursor(Context context, String gameFolder) {
        super(context);
        scale = getResources().getDisplayMetrics().density;
        arrow.moveTo(0, 0);
        arrow.lineTo(0, 22);
        arrow.lineTo(6, 16);
        arrow.lineTo(10, 24);
        arrow.lineTo(14, 22);
        arrow.lineTo(10, 14);
        arrow.lineTo(18, 14);
        arrow.close();
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        new Thread(() -> {
            try {
                Bitmap cursor = readGameCursor(new File(gameFolder, "pc_arch_level2.bin"));
                post(() -> {
                    original = cursor;
                    invalidate();
                });
            } catch (IOException | SecurityException error) {
                android.util.Log.w("HRControls", "Game cursor unavailable", error);
            }
        }, "HR menu cursor").start();
    }

    private static Bitmap readGameCursor(File archive) throws IOException {
        byte[] packed = new byte[CURSOR_PACKED_SIZE];
        try (RandomAccessFile file = new RandomAccessFile(archive, "r")) {
            file.seek(CURSOR_OFFSET);
            file.readFully(packed);
        }
        byte[] data = new byte[5588];
        try (DataInputStream stream = new DataInputStream(
                 new InflaterInputStream(new ByteArrayInputStream(packed)))) {
            stream.readFully(data);
            if (stream.read() != -1) throw new IOException("Unexpected cursor length");
        }
        ByteBuffer dds = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        if (dds.getInt(0) != 0x20534444 || dds.getInt(4) != 124
                || dds.getInt(12) != 32 || dds.getInt(16) != 32
                || dds.getInt(88) != 32 || dds.getInt(92) != 0x00ff0000
                || dds.getInt(96) != 0x0000ff00 || dds.getInt(100) != 0x000000ff
                || dds.getInt(104) != 0xff000000)
            throw new IOException("Unexpected cursor format");
        int[] pixels = new int[32 * 32];
        dds.position(128);
        dds.slice().order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(pixels);
        return Bitmap.createBitmap(pixels, 32, 32, Bitmap.Config.ARGB_8888);
    }

    void pointAt(int x, int y, boolean persistent) {
        this.x = x;
        this.y = y;
        shown = true;
        removeCallbacks(hide);
        if (!persistent) postDelayed(hide, 850);
        invalidate();
    }

    void clearPointer() {
        removeCallbacks(hide);
        shown = false;
        invalidate();
    }

    @Override protected void onDraw(Canvas canvas) {
        if (!shown) return;
        int saved = canvas.save();
        canvas.translate(x * getWidth() / 10000f, y * getHeight() / 10000f);
        canvas.scale(scale, scale);
        if (original != null) {
            paint.setFilterBitmap(true);
            canvas.drawBitmap(original, null, bitmapBounds, paint);
            canvas.restoreToCount(saved);
            return;
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xffecfbff);
        canvas.drawPath(arrow, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(1.25f);
        paint.setColor(0xff162934);
        canvas.drawPath(arrow, paint);
        canvas.restoreToCount(saved);
    }
}
