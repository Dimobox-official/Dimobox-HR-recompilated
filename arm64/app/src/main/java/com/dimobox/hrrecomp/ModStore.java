package com.dimobox.hrrecomp;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

/** One mod at a time in the original host's private Overlay/data. */
final class ModStore {
    private static final long MIB = 1024L * 1024;
    private static final int MAX_ENTRIES = 2048;
    private static final LinkOption NO_LINK = LinkOption.NOFOLLOW_LINKS;
    final Path mods, overlay;
    private static final String MARK = ".oneshot-owner";

    ModStore(File internal) {
        mods = internal.toPath().resolve("mods");
        overlay = internal.toPath().resolve("game-data/Overlay");
    }

    private static void check(boolean ok, String why) throws IOException {
        if (!ok) throw new IOException(why);
    }
    private static boolean validId(String id) { return id.matches("[a-z0-9_-]{1,32}"); }
    private static String label(Path file, String fallback) throws IOException {
        check(Files.isRegularFile(file, NO_LINK) && Files.size(file) <= 32768, "Некорректный mod.ini");
        String ru = "", en = "";
        try (BufferedReader in = Files.newBufferedReader(file, StandardCharsets.UTF_8)) {
            String s;
            while ((s = in.readLine()) != null) {
                check(s.indexOf(0) < 0, "Двоичный mod.ini");
                int n = s.indexOf('=');
                if (n < 0) continue;
                String key = s.substring(0, n).trim(), value = s.substring(n+1).trim();
                if (value.isEmpty() || value.getBytes(StandardCharsets.UTF_8).length > 64 ||
                    value.matches(".*[\\p{Cc}\\p{Cf}].*")) continue;
                if ("name_ru".equals(key)) ru = value;
                if ("name_en".equals(key)) en = value;
            }
        }
        return !ru.isEmpty() ? ru : !en.isEmpty() ? en : fallback;
    }

    SortedMap<String,String> installed() throws IOException {
        SortedMap<String,String> list = new TreeMap<>();
        if (!Files.exists(mods, NO_LINK)) return list;
        check(Files.isDirectory(mods, NO_LINK), "Папка mods недоступна");
        try (DirectoryStream<Path> entries = Files.newDirectoryStream(mods)) {
            for (Path dir : entries) {
                String id = dir.getFileName().toString();
                if (!validId(id) || !Files.isDirectory(dir, NO_LINK)) continue;
                Path ini = dir.resolve("mod.ini");
                if (!Files.isRegularFile(ini, NO_LINK) || Files.size(ini) > 32768 ||
                    !Files.isRegularFile(dir.resolve(MARK), NO_LINK)) continue;
                try { list.put(id, label(ini, id)); }
                catch (IOException ignored) { list.put(id, id); }
            }
        }
        return list;
    }
    private static String marker(Path dir) throws IOException {
        Path f = dir.resolve(MARK);
        check(Files.isDirectory(dir, NO_LINK) && Files.isRegularFile(f, NO_LINK) &&
            Files.size(f) <= 80, "Неизвестный владелец папки data. Изменения отменены.");
        String s = new String(Files.readAllBytes(f), StandardCharsets.US_ASCII);
        check(s.matches("[a-z0-9_-]{1,32}:[a-f0-9-]{36}"), "Повреждена метка владельца data");
        return s;
    }
    private void verifyPaths() throws IOException {
        for (Path dir : new Path[]{mods, overlay.getParent(), overlay})
            check(!Files.exists(dir, NO_LINK) || Files.isDirectory(dir, NO_LINK), "Подмена каталога");
    }
    String active() throws IOException {
        verifyPaths();
        Path data = overlay.resolve("data");
        if (!Files.exists(data, NO_LINK)) return "";
        String token = marker(data);
        String id = token.substring(0, token.indexOf(':'));
        Path pack = mods.resolve(id);
        check(token.equals(marker(pack)) && !Files.exists(pack.resolve("data"), NO_LINK),
              "Не подтверждён владелец data. Папка сохранена без изменений.");
        return id;
    }
    // Both directories are on the same private volume. Never replace or delete
    // an overlay. Move it back into the authenticated package before switching.
    synchronized void select(String id) throws IOException {
        String previous = active();
        if (previous.equals(id)) return;
        if (!id.isEmpty()) {
            check(validId(id), "Недопустимый ID");
            Path pack = mods.resolve(id);
            String saved = marker(pack);
            check(saved.startsWith(id + ":") && saved.equals(marker(pack.resolve("data"))),
                  "Не удалось подтвердить владельца выбранного мода");
        }
        Files.createDirectories(overlay);
        Path dest = overlay.resolve("data");
        Path old = previous.isEmpty() ? null : mods.resolve(previous).resolve("data");
        if (old != null) Files.move(dest, old);
        try {
            if (!id.isEmpty()) Files.move(mods.resolve(id).resolve("data"), dest);
        } catch (IOException err) {
            if (old != null && !Files.exists(dest, NO_LINK)) Files.move(old, dest);
            throw err;
        }
    }

    // Bound the central directory before opening ZipFile. Single-volume, non-ZIP64 only.
    private static int checkDirectory(Path path) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(path.toFile(), "r")) {
            long size = f.length();
            check(size >= 22 && size <= 128*MIB, "Нужен ZIP объёмом до 128 МиБ");
            byte[] data = new byte[(int)Math.min(65557L, size)];
            f.seek(size - data.length);
            f.readFully(data);
            java.nio.ByteBuffer b = java.nio.ByteBuffer.wrap(data).order(java.nio.ByteOrder.LITTLE_ENDIAN);
            for (int p = data.length - 22; p >= 0; --p) {
                if (b.getInt(p) != 0x06054b50 || p+22+(b.getShort(p+20)&65535) != data.length) continue;
                int count = b.getShort(p+10)&65535;
                long length = b.getInt(p+12)&0xffffffffL, start = b.getInt(p+16)&0xffffffffL;
                check(b.getInt(p+4) == 0 && count == (b.getShort(p+8)&65535) &&
                      count > 0 && count <= MAX_ENTRIES && length <= 4*MIB &&
                      start+length == size-data.length+p, "Слишком сложный или повреждённый ZIP");
                return count;
            }
        }
        throw new IOException("Повреждён заголовок ZIP");
    }
    private static String safePath(ZipEntry e) throws IOException {
        String name = e.getName();
        if (e.isDirectory()) name = name.substring(0, name.length()-1);
        String[] parts = name.split("/", -1);
        check(parts.length <= 23 && name.getBytes(StandardCharsets.UTF_8).length <= 512,
              "Слишком длинный путь в ZIP");
        for (String part : parts) {
            check(!part.isEmpty() && !part.startsWith(".") && !part.endsWith(".") && part.equals(part.trim()) &&
                  !part.matches(".*[\\\\:\\p{Cc}\\p{Cf}*?<>\"|].*") && part.getBytes(StandardCharsets.UTF_8).length <= 180,
                  "Недопустимый путь в ZIP");
        }
        return name;
    }
    private static long limit(String s) throws IOException {
        if (s.equals("mod.ini")) return 32768;
        if (s.endsWith(".hvm") || s.endsWith(".hva"))
            throw new IOException("Мод HVM/HVA предназначен для нативной версии. В этом лаунчере выбери ZIP из Mods/Original со скриптами или текстурами.");
        if (s.startsWith("data/")) {
            if (s.endsWith(".dds")) return 64*MIB;
            if (s.endsWith(".nut") || s.endsWith(".inc")) return 4*MIB;
        }
        throw new IOException("Тип файла не поддерживается — " + s);
    }
    static long copy(InputStream input, Path output, long max, CRC32 crc) throws IOException {
        long length = 0;
        try (OutputStream out = Files.newOutputStream(output, StandardOpenOption.CREATE_NEW, StandardOpenOption.WRITE)) {
            byte[] buf = new byte[65536];
            for (int n; (n = input.read(buf)) != -1;) {
                if (Thread.currentThread().isInterrupted()) throw new InterruptedIOException("Импорт прерван");
                length += n;
                check(length <= max, "Превышен допустимый размер файла");
                if (crc != null) crc.update(buf, 0, n);
                out.write(buf, 0, n);
            }
        }
        return length;
    }
    private static void verify(Path p, String name) throws IOException {
        if (name.equals("mod.ini")) { label(p, ""); return; }
        if (name.endsWith(".nut") || name.endsWith(".inc")) {
            byte[] text = Files.readAllBytes(p);
            check(text.length != 0 && !(text.length >= 2 && text[0] == -6 && text[1] == -6),
                  "Ожидается исходный текст — " + name);
            for (byte b : text) check(b != 0, "Двоичный файл вместо текста");
            StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(text));
        } else {
            byte[] head = new byte[12];
            try (DataInputStream in = new DataInputStream(Files.newInputStream(p))) { in.readFully(head); }
            String h = new String(head, StandardCharsets.US_ASCII);
            check(h.startsWith("DDS ") && Files.size(p) >= 128, "Неверный формат — " + name);
        }
    }
    static void clean(Path root) throws IOException {
        if (Files.isDirectory(root, NO_LINK)) {
            try (DirectoryStream<Path> entries = Files.newDirectoryStream(root)) {
                for (Path child : entries) clean(child);
            }
        }
        Files.deleteIfExists(root);
    }
    String install(InputStream stream, String displayName, File cache) throws IOException {
        Path temp = Files.createTempDirectory(cache.toPath(), ".mod-");
        try {
            Path file = temp.resolve("import.zip");
            copy(stream, file, 128*MIB, null);
            int count = checkDirectory(file);
            try (ZipFile zip = new ZipFile(file.toFile())) {
                check(zip.size() == count, "Некорректное число файлов");
                String prefix = null;
                Map<String,ZipEntry> contents = new LinkedHashMap<>();
                Set<String> seen = new HashSet<>();
                for (Enumeration<? extends ZipEntry> it = zip.entries(); it.hasMoreElements();) {
                    ZipEntry e = it.nextElement();
                    String s = safePath(e);
                    check(seen.add(s.toLowerCase(Locale.ROOT)), "Повторяющийся путь в ZIP");
                    if (s.endsWith(".hvm") || s.endsWith(".hva")) limit(s);
                    if (e.isDirectory()) { check(e.getSize() == 0, "Некорректная папка"); continue; }
                    if (s.equals("mod.ini") || s.endsWith("/mod.ini")) {
                        check(prefix == null, "Один ZIP должен содержать один мод");
                        prefix = s.substring(0, s.length()-7);
                    }
                    contents.put(s,e);
                }
                check(prefix != null, "В архиве отсутствует mod.ini");
                String id = prefix.isEmpty() ? displayName.replaceFirst("(?i)\\.zip$", "").toLowerCase(Locale.ROOT)
                                             : prefix.substring(0, prefix.length()-1);
                check(validId(id), "Для имени мода нужны 1–32 символа a–z, 0–9, _ или -");
                check(contents.size() > 1, "Моды только с настройками mod.ini предназначены для нативной версии. Выбери ZIP из Mods/Original с файлами в data/.");
                verifyPaths();
                Files.createDirectories(mods);
                check(Files.isDirectory(mods, NO_LINK), "Папка mods недоступна");
                Path dest = mods.resolve(id);
                check(!Files.exists(dest, NO_LINK), "Мод «" + id + "» уже установлен. Файлы сохранены без изменений.");
                Path stage = Files.createTempDirectory(mods, ".install-");
                try {
                    long total = 0;
                    for (Map.Entry<String,ZipEntry> item : contents.entrySet()) {
                        check(item.getKey().startsWith(prefix), "Файл вне папки мода");
                        String name = item.getKey().substring(prefix.length());
                        Path output = stage.resolve(name).normalize();
                        check(output.startsWith(stage), "Файл вне папки импорта");
                        ZipEntry e = item.getValue();
                        long maximum = Math.min(limit(name), 256*MIB-total);
                        check(e.getSize() >= 0 && e.getSize() <= maximum, "Превышен лимит распаковки");
                        Files.createDirectories(output.getParent());
                        CRC32 checksum = new CRC32();
                        try (InputStream in = zip.getInputStream(e)) {
                            long length = copy(in, output, maximum, checksum);
                            check(e.getSize() == length && e.getCrc() == checksum.getValue(), "Повреждён файл — " + name);
                            total += length;
                        }
                        verify(output, name);
                    }
                    byte[] owner = (id + ":" + UUID.randomUUID()).getBytes(StandardCharsets.US_ASCII);
                    Files.write(stage.resolve(MARK), owner, StandardOpenOption.CREATE_NEW);
                    Files.write(stage.resolve("data").resolve(MARK), owner, StandardOpenOption.CREATE_NEW);
                    Files.move(stage, dest);
                    return id;
                } finally { clean(stage); }
            }
        } finally { clean(temp); }
    }
}
