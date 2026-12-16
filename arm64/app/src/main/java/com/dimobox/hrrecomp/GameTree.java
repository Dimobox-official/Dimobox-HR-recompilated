package com.dimobox.hrrecomp;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class GameTree {
    private static final String[] COLUMNS = {
        Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_SIZE, Document.COLUMN_MIME_TYPE
    };

    static final class Entry {
        final String name;
        final Uri uri;
        final long size;

        Entry(String name, Uri uri, long size) {
            this.name = name;
            this.uri = uri;
            this.size = size;
        }
    }

    final List<Entry> files = new ArrayList<>();
    long bytes;
    boolean unknown;
    File direct;

    static GameTree open(Context context, Uri tree, File primary) throws IOException {
        GameTree result = new GameTree();
        String id = DocumentsContract.getTreeDocumentId(tree);
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        Set<String> names = new HashSet<>();
        try (Cursor cursor = context.getContentResolver().query(children, COLUMNS, null, null, null)) {
            if (cursor == null) throw new IOException("Не удалось прочитать папку.");
            while (cursor.moveToNext()) {
                String name = cursor.getString(1);
                if (!GameFiles.importable(name) || Document.MIME_TYPE_DIR.equals(cursor.getString(3))) continue;
                if (!names.add(name)) throw new IOException("Повторяется имя файла " + name);
                long size = cursor.isNull(2) ? -1 : cursor.getLong(2);
                if (size == 0) throw new IOException("Пустой файл " + name);
                if (size < 0) result.unknown = true;
                else result.bytes = Math.addExact(result.bytes, size);
                Uri uri = DocumentsContract.buildDocumentUriUsingTree(tree, cursor.getString(0));
                result.files.add(new Entry(name, uri, size));
            }
        }
        if (result.files.isEmpty()) throw new IOException("Выбери папку с hr.Win32.exe или pc_arch_*.bin.");
        if ("com.android.externalstorage.documents".equals(tree.getAuthority())) {
            int split = id.indexOf(':');
            if (split > 0) {
                String volume = id.substring(0, split);
                File root = "primary".equalsIgnoreCase(volume) ? primary : null;
                if (root == null && Build.VERSION.SDK_INT >= 30) {
                    for (StorageVolume item : context.getSystemService(StorageManager.class).getStorageVolumes()) {
                        if (volume.equalsIgnoreCase(item.getUuid())) root = item.getDirectory();
                    }
                }
                if (root != null) {
                    File dir = new File(root, id.substring(split + 1)).getCanonicalFile();
                    if (dir.getPath().startsWith(root.getCanonicalPath() + File.separator)
                            && result.readable(dir)) result.direct = dir;
                }
            }
        }
        return result;
    }

    private boolean readable(File dir) {
        for (Entry entry : files) {
            File file = new File(dir, entry.name);
            if (!file.isFile() || !file.canRead() || (entry.size > 0 && file.length() != entry.size)) return false;
        }
        return true;
    }

    interface Progress { void report(String name, long bytes); }

    File copy(Context context, File privateRoot, Progress progress) throws IOException {
        if (bytes > privateRoot.getUsableSpace()) throw new IOException("Недостаточно места для импорта.");
        File destination = Files.createTempDirectory(privateRoot.toPath(), "hr-import-").toFile();
        boolean complete = false;
        try {
            byte[] buffer = new byte[1024 * 1024];
            long total = 0;
            boolean haveExe = false;
            for (Entry file : files) {
                /* GOG and other builds ship a different hr.Win32.exe; the port runs its
                 * built-in one, so only a matching-size EXE is worth copying. */
                if (file.name.equals("hr.Win32.exe") && file.size != GameFiles.EXE_SIZE) continue;
                long count = 0;
                progress.report(file.name, total);
                try (InputStream input = context.getContentResolver().openInputStream(file.uri);
                     FileOutputStream output = new FileOutputStream(new File(destination, file.name))) {
                    if (input == null) throw new IOException("Не удалось открыть " + file.name);
                    int n;
                    while ((n = input.read(buffer)) != -1) {
                        if (Thread.currentThread().isInterrupted()) throw new IOException("Импорт отменён.");
                        output.write(buffer, 0, n);
                        total += n;
                        count += n;
                        if ((total >> 24) != ((total - n) >> 24)) progress.report(file.name, total);
                    }
                }
                if (count == 0 || (file.size >= 0 && count != file.size))
                    throw new IOException("Неполная копия " + file.name);
                if (file.name.equals("hr.Win32.exe")) haveExe = true;
            }
            if (!haveExe) {
                progress.report("hr.Win32.exe (встроенный)", total);
                extractBundledExe(context, destination);
            }
            if (!new File(destination, ".ready").createNewFile()) throw new IOException("Не удалось сохранить импорт.");
            complete = true;
            return destination;
        } finally {
            if (!complete) {
                for (Entry file : files) new File(destination, file.name).delete();
                new File(destination, "hr.Win32.exe").delete();
                destination.delete();
            }
        }
    }

    /* The port is built from one Steam hr.Win32.exe; ship it so installations whose own
     * EXE differs (GOG, retail, repacks) still run over their compatible archives. */
    static void extractBundledExe(Context context, File destination) throws IOException {
        File exe = new File(destination, "hr.Win32.exe");
        File temp = File.createTempFile("hr-exe-", ".tmp", destination);
        try {
            try (InputStream input = context.getAssets().open("hr.Win32.exe");
                 FileOutputStream output = new FileOutputStream(temp)) {
                byte[] buffer = new byte[1024 * 1024];
                int n;
                while ((n = input.read(buffer)) != -1) output.write(buffer, 0, n);
            }
            if (temp.length() != GameFiles.EXE_SIZE || !GameFiles.SHA256.equals(GameFiles.sha256(temp)))
                throw new IOException("Встроенный EXE повреждён.");
            if (!temp.renameTo(exe)) throw new IOException("Не удалось сохранить hr.Win32.exe.");
        } finally {
            temp.delete();
        }
    }
}
