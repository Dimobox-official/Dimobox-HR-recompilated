package com.dimobox.hrrecomp;

import android.app.*;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.widget.*;
import java.io.*;
import java.util.*;

/** Separate from driver ZIP import. Never runs code or requests storage access. */
final class ModMenu {
    static final int PICK = 137;
    private final Activity a;
    private final ModStore store;
    private final Button select;
    ModMenu(Launcher ui, LinearLayout menu) {
        a = ui.a;
        store = new ModStore(a.getFilesDir());
        LinearLayout row = ui.box(true);
        Button pick = ui.action("Импортировать мод", this::pick);
        select = ui.action("Моды", this::choose);
        LinearLayout.LayoutParams left = new LinearLayout.LayoutParams(0,-2,1.35f);
        left.rightMargin = ui.dp(7);
        row.addView(pick, left);
        row.addView(select, new LinearLayout.LayoutParams(0,-2,1));
        ui.add(menu, row);
        refresh();
    }
    private void refresh() {
        try {
            String id = store.active();
            select.setText(id.isEmpty() ? "Моды" : "Мод · " + id);
        } catch (IOException e) { select.setText("Моды · !"); }
    }
    private void pick() {
        try {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("*/*").putExtra(Intent.EXTRA_LOCAL_ONLY, true)
                .putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"application/zip", "application/x-zip-compressed",
                    "application/octet-stream"});
            a.startActivityForResult(i, PICK);
        } catch (ActivityNotFoundException e) { alert("Системный выбор файлов недоступен."); }
    }
    private void alert(String s) {
        new AlertDialog.Builder(a).setTitle("Моды для оригинальной игры")
            .setMessage(s).setPositiveButton("Закрыть", null).show();
    }
    private void enable(String id) {
        try {
            store.select(id);
            refresh();
            Toast.makeText(a, id.isEmpty() ? "Моды отключены" : "Включён мод " + id,
                           Toast.LENGTH_SHORT).show();
        } catch (IOException e) { alert(e.getMessage()); }
    }
    private void choose() {
        try {
            String active = store.active();
            SortedMap<String,String> list = store.installed();
            if (list.isEmpty()) {
                new AlertDialog.Builder(a).setTitle("Установленных модов нет")
                    .setMessage("Выбери ZIP с mod.ini и папкой data. Поддерживаются текстовые .nut, .inc и текстуры .dds. Включай только моды из доверенных источников.")
                    .setPositiveButton("Импортировать мод", (d,w) -> pick())
                    .setNegativeButton("Отмена", null).show();
                return;
            }
            ArrayList<String> ids = new ArrayList<>(), labels = new ArrayList<>();
            ids.add(""); labels.add("Без модов");
            for (String id : list.keySet()) {
                ids.add(id);
                labels.add(list.get(id) + "  ·  " + id);
            }
            int[] choice = {Math.max(0, ids.indexOf(active))};
            new AlertDialog.Builder(a).setTitle("Мод для следующего запуска")
                .setSingleChoiceItems(labels.toArray(new String[0]), choice[0], (d,i) -> choice[0] = i)
                .setPositiveButton("Применить", (d,w) -> enable(ids.get(choice[0])))
                .setNegativeButton("Отмена", null).show();
        } catch (IOException e) { alert(e.getMessage()); }
    }
    private String name(Uri uri) {
        try (Cursor c = a.getContentResolver().query(uri,
                new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getString(0);
        } catch (RuntimeException ignored) {}
        return "";
    }
    void imported(Uri uri) {
        if (!"content".equals(uri.getScheme())) { alert("Выберите ZIP в системном проводнике."); return; }
        AlertDialog busy = new AlertDialog.Builder(a).setTitle("Проверка ZIP")
            .setMessage("Распаковка во временную папку…").setCancelable(false).show();
        new Thread(() -> {
            String result = null, error = null;
            try (InputStream input = a.getContentResolver().openInputStream(uri)) {
                if (input == null) throw new IOException("Не удалось прочитать ZIP");
                result = store.install(input, name(uri), a.getCacheDir());
            } catch (Exception e) {
                error = e.getMessage() == null ? "Повреждённый или неподдерживаемый архив." : e.getMessage();
            }
            final String id = result, problem = error;
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                busy.dismiss();
                if (problem != null) { alert(problem); return; }
                refresh();
                new AlertDialog.Builder(a).setTitle("Установлен мод " + id)
                    .setMessage("Подключить его вместо текущего мода при следующем запуске? Включайте только проверенные моды.")
                    .setPositiveButton("Включить", (d,w) -> enable(id))
                    .setNegativeButton("Оставить выключенным", null).show();
            });
        }, "Mod ZIP").start();
    }
}
