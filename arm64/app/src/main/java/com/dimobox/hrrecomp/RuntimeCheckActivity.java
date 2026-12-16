package com.dimobox.hrrecomp;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public final class RuntimeCheckActivity extends Activity {
    static final String GAME_DIR = "com.dimobox.hrrecomp.GAME_DIR";
    static final String DATA_DIR = "runtime-check";
    static final String LOG_NAME = "hrredux-recomp.log";
    private static final int LOG_TAIL_BYTES = 24 * 1024;
    private TextView status;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = Math.round(20 * getResources().getDisplayMetrics().density);
        content.setPadding(padding, padding, padding, padding);

        Button close = new Button(this);
        close.setText("Вернуться к файлам");
        close.setOnClickListener(v -> finish());
        content.addView(close);

        String gamePath = getIntent().getStringExtra(GAME_DIR);
        Button probe = new Button(this);
        probe.setText("Проба старта EXE");
        probe.setEnabled(false);
        probe.setOnClickListener(v -> {
            Intent intent = new Intent(this, DxvkCheckActivity.class);
            intent.putExtra(GAME_DIR, gamePath);
            intent.putExtra("probe", true);
            startActivity(intent);
        });
        content.addView(probe);

        status = new TextView(this);
        status.setTextIsSelectable(true);
        status.setText("Проверяю загрузчик оригинального hr.Win32.exe…");
        content.addView(status);

        ScrollView scroll = new ScrollView(this);
        scroll.addView(content);
        setContentView(scroll);

        String game = getIntent().getStringExtra(GAME_DIR);
        if (game == null || !new File(game).isAbsolute()) {
            status.setText("Укажи папку оригинальной игры.");
            return;
        }
        File data = new File(getFilesDir(), DATA_DIR);
        new Thread(() -> {
            String diagnostic;
            boolean compatible;
            try {
                String mismatch = GameFiles.verifyExe(new File(game));
                compatible = mismatch == null;
                diagnostic = compatible ? check(game,data) : mismatch;
            } catch (IOException | SecurityException e) {
                compatible = false;
                diagnostic = "Ошибка проверки EXE. " + e.getMessage();
            }
            final String result = diagnostic;
            boolean enable = compatible && result.contains("CRT records=3475 missing=0 version=1 PASS");
            runOnUiThread(() -> {
                if (!isFinishing() && !isDestroyed()) {
                    probe.setEnabled(enable);
                    status.setText(result + (enable ? "\n\nПроба вызывает точку входа игры. Без архивов загрузка уровня невозможна. Журнал пробы доступен на экране файлов." : ""));
                }
            });
        }, "HR PE loader").start();
    }

    private static String check(String game, File data) {
        File log = new File(data, LOG_NAME);
        try {
            Files.deleteIfExists(log.toPath());
            System.loadLibrary("hr_runtime_check");
            int code = nativeCheck(game.getBytes(StandardCharsets.UTF_8),
                    data.getAbsolutePath().getBytes(StandardCharsets.UTF_8));
            String title;
            switch (code) {
                case 0:
                    title = "Проверены EXE версии 1.1.3.0, гостевая память и 3475 стартовых адресов. "
                            + "Нереализованные импорты перечислены в журнале.";
                    break;
                case 65:
                    title = "Не удалось выделить адресное пространство для x86.";
                    break;
                case 66:
                    title = "Не удалось открыть папку игры или создать каталог диагностики.";
                    break;
                case 67:
                    title = "Не удалось загрузить hr.Win32.exe. Проверь версию файла по журналу.";
                    break;
                case 71:
                    title = "Не прошла проверка стартовых функций или версии 1.1.3.0.";
                    break;
                default:
                    title = "Проверка загрузчика завершилась с кодом " + code + ".";
                    break;
            }
            if (!log.isFile()) return title;
            return title + "\n\n" + readLog(log);
        } catch (IOException | UnsatisfiedLinkError error) {
            return "Проверка загрузчика недоступна: " + error.getLocalizedMessage();
        }
    }

    static String readLog(File log) throws IOException {
        try (RandomAccessFile file = new RandomAccessFile(log, "r")) {
            long length = file.length();
            byte[] tail = new byte[(int) Math.min(length, LOG_TAIL_BYTES)];
            file.seek(length - tail.length);
            file.readFully(tail);
            return new String(tail, StandardCharsets.UTF_8);
        }
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        // This activity has its own process. The host's address space is initialized once per process.
        if (isFinishing()) Process.killProcess(Process.myPid());
    }

    private static native int nativeCheck(byte[] game, byte[] data);
}
