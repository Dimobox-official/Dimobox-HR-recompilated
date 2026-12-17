package com.dimobox.hrrecomp;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;
import java.util.function.Predicate;

final class GameFiles {
    static final String EXE = "hr.Win32.exe";
    static final String NEED_EXE = "Нужен hr.Win32.exe из твоей копии Hard Reset Redux для Steam 1.1.3.0. "
            + "Скопируй его в одну папку с архивами pc_arch_*.bin и выбери эту папку.";
    // The campaign requires all eight core archives. Survival DLC is optional.
    private static final String[] CORE = {
        "pc_arch_level11.bin",
        "pc_arch_level2.bin",
        "pc_arch_low3.bin",
        "pc_arch_low3b.bin",
        "pc_arch_low4.bin",
        "pc_arch_mid1.bin",
        "pc_arch_mid3.bin",
        "pc_arch_scripts.bin"
    };
    private static final String[] DLC = {
        "pc_arch_dlc0_hall_surv.bin",
        "pc_arch_dlc0_pad_surv.bin",
        "pc_arch_dlc1_boss_arena.bin",
        "pc_arch_dlc1_boss_arena_surv.bin",
        "pc_arch_dlc1_crusher.bin",
        "pc_arch_dlc1_factory.bin",
        "pc_arch_dlc1_factory_inside.bin",
        "pc_arch_dlc1_factory_inside_surv.bin",
        "pc_arch_dlc1_junkyard.bin"
    };
    private static final String[] REQUIRED = concat(CORE, DLC);

    private static String[] concat(String[] a, String[] b) {
        String[] result = new String[a.length + b.length];
        System.arraycopy(a, 0, result, 0, a.length);
        System.arraycopy(b, 0, result, a.length, b.length);
        return result;
    }
    private static final String[] COMMON = {"game"};

    static List<File> sharedDirectories(File root) {
        List<File> result = new ArrayList<>();
        for (String folder : COMMON) result.add(new File(root, folder));
        return result;
    }

    static boolean importable(String name) {
        return name != null && (name.equals(EXE) || name.matches("pc_arch_[A-Za-z0-9_.-]+[.]bin"));
    }

    static List<String> missingCoreNames(Set<String> names) {
        List<String> missing = new ArrayList<>(Arrays.asList(CORE));
        missing.removeAll(names);
        return missing;
    }

    static File defaultDirectory(File sharedStorage) {
        return new File(sharedStorage, COMMON[0]);
    }

    static File find(File preferred, File appDirectory, File sharedStorage) {
        return findDirectory(preferred, appDirectory, sharedStorage, candidate -> missingCoreArchives(candidate).isEmpty());
    }

    static File findGame(File preferred, File appDirectory, File sharedStorage) {
        return scan(preferred, appDirectory, sharedStorage, null).game;
    }

    static final long EXE_SIZE=8738304L;
    static final String SHA256="cffb6ec191d1bee8bcc68936f2559c9598b4be50e3eea3dc663a104a8d00250c";
    // GOG uses another code layout. Recognize it to give an actionable error.
    static final long GOG_EXE_SIZE=8701952L;
    static final String GOG_SHA256="bcbc8f74b78d0b3eca945ba779e3d971b75505fde7cc557e12e5a119bc6cbe8e";

    static List<File> completedImports(File internal) {
        List<File> dirs = new ArrayList<>();
        if (internal == null) return dirs;
        File[] imported = internal.listFiles(f -> f.getName().startsWith("hr-import-") &&
                Files.isDirectory(f.toPath(), LinkOption.NOFOLLOW_LINKS) &&
                Files.isRegularFile(f.toPath().resolve(".ready"), LinkOption.NOFOLLOW_LINKS));
        if (imported != null) {
            Arrays.sort(imported, (a,b) -> Long.compare(b.lastModified(), a.lastModified()));
            dirs.addAll(Arrays.asList(imported));
        }
        return dirs;
    }

    static final class Selection {
        File game, executable, archives;
        String problem;
    }

    // Run on a worker. A saved path or marker is only a hint, never a checksum.
    static Selection scan(File preferred, File appDirectory, File sharedStorage, File internal) {
        Set<File> dirs = new LinkedHashSet<>();
        if (preferred != null) dirs.add(preferred);
        dirs.addAll(sharedDirectories(sharedStorage));
        if (appDirectory != null) dirs.add(appDirectory);
        dirs.addAll(completedImports(internal));
        Selection result = new Selection();
        for (File dir : dirs) {
            boolean complete = missingCoreArchives(dir).isEmpty();
            if (complete && result.archives == null) result.archives = dir;
            if (!new File(dir,EXE).isFile()) continue;
            String problem;
            try {
                problem = verifyExe(dir);
            } catch (IOException | SecurityException error) {
                problem = "Не удалось прочитать hr.Win32.exe. Проверь доступ к папке.";
            }
            if (problem != null) {
                if (result.problem == null && (complete || dir.equals(preferred))) result.problem = problem;
                continue;
            }
            if (result.executable == null) result.executable = dir;
            if (complete) {
                result.game = result.archives = result.executable = dir;
                result.problem = null;
                break;
            }
        }
        return result;
    }

    static String sha256(File file) throws IOException {
        try (FileInputStream in = new FileInputStream(file)) {
            java.security.MessageDigest hash = java.security.MessageDigest.getInstance("SHA-256");
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) != -1) hash.update(buf, 0, n);
            StringBuilder hex = new StringBuilder();
            for (byte b : hash.digest()) hex.append(String.format(java.util.Locale.ROOT, "%02x", b & 255));
            return hex.toString();
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }

    static boolean matchesBuild(File dir) throws IOException {
        return verifyExe(dir)==null;
    }

    static String verifyExe(File dir) throws IOException {
        File exe = new File(dir, EXE);
        long bytes = exe.length();
        if (!Files.isRegularFile(exe.toPath(), LinkOption.NOFOLLOW_LINKS)) return NEED_EXE;
        if (bytes != EXE_SIZE) {
            if (bytes == GOG_EXE_SIZE && GOG_SHA256.equals(sha256(exe)))
                return "Этот hr.Win32.exe из GOG несовместим с портом. " + NEED_EXE;
            return "Неверный размер hr.Win32.exe ("+bytes+" байт, ожидается "+EXE_SIZE+"). "+NEED_EXE;
        }
        String hex = sha256(exe);
        return SHA256.equals(hex)?null:"SHA-256 hr.Win32.exe не совпадает. "+NEED_EXE+"\nSHA-256 файла\n"+hex+"\nОжидается\n"+SHA256;
    }

    // Destination is a fresh, unpublished import. Validate before copying gigabytes of archives.
    static void copyExecutable(InputStream input, File destination) throws IOException {
        if (input == null) throw new IOException(NEED_EXE);
        Path output = destination.toPath().resolve(EXE);
        byte[] buffer = new byte[65536];
        long count = 0;
        try (OutputStream out = Files.newOutputStream(output, StandardOpenOption.CREATE_NEW, StandardOpenOption.WRITE)) {
            for (int n; (n = input.read(buffer)) != -1;) {
                if (Thread.currentThread().isInterrupted()) throw new IOException("Импорт отменён.");
                count += n;
                if (count > EXE_SIZE) throw new IOException("Слишком большой hr.Win32.exe. " + NEED_EXE);
                out.write(buffer,0,n);
            }
        }
        String issue = verifyExe(destination);
        if (issue != null) throw new IOException(issue);
    }

    // Only the app-private overlay is managed here. Never rewrite a PC autoexec.cfg.
    static void configureOffline(File privateData,boolean offline) throws IOException {
        configureDisplay(privateData,offline,"stock");
    }
    private static byte[] displayConfig(String profile, boolean lamp) {
        String base="s_use_steam 0\r\n";
        String stable="r_ssao_temporal_enabled 0\r\npp_film_grain_enable 0\r\n"
            +"pp_ca_enable 0\r\npp_color_grading_enable 0\r\nr_animatix_text_partial_clear 0\r\n";
        String fast="r_ssao 0\r\npp_dof_enable 0\r\npp_sun_shafts_enable 0\r\n"
            +"r_shadows_point 0\r\nr_shadows_spot 0\r\npp_radial_blur_enable 0\r\n";
        if ("smooth60".equals(profile)) base+=stable+fast+"r_texture_quality 1\r\n";
        else if ("fast".equals(profile)) base+=stable+fast;
        else if ("stable".equals(profile)) base+=stable;
        if (lamp) base+="bind +f \"flashlight_toggle\"\r\n";
        return base.getBytes(java.nio.charset.StandardCharsets.US_ASCII);
    }
    private static boolean ours(byte[] bytes) {
        for (String p:new String[]{"stock","stable","fast","smooth60"})
            if (java.util.Arrays.equals(bytes,displayConfig(p,false)) ||
                    java.util.Arrays.equals(bytes,displayConfig(p,true))) return true;
        return false;
    }
    static void configureDisplay(File privateData, boolean offline,String profile) throws IOException {
        configureDisplay(privateData,offline,profile,false);
    }
    static void configureDisplay(File privateData, boolean offline,String profile,boolean lamp) throws IOException {
        java.nio.file.Path overlay=privateData.toPath().resolve("Overlay");
        java.nio.file.Path path=overlay.resolve("autoexec.cfg");
        byte[] content=displayConfig(profile,lamp);
        if(java.nio.file.Files.exists(path)) {
            byte[] prev=java.nio.file.Files.isRegularFile(path,java.nio.file.LinkOption.NOFOLLOW_LINKS)
                    && java.nio.file.Files.size(path)<=1024 ? java.nio.file.Files.readAllBytes(path):null;
            if(!ours(prev)) {
                if(offline)throw new IOException("В папке настроек порта уже есть свой autoexec.cfg. Он оставлен без изменений.");
                return;
            }
            if(!offline){java.nio.file.Files.delete(path);return;}
            if(java.util.Arrays.equals(prev,content))return;
        }
        if(offline) {
            java.nio.file.Files.createDirectories(overlay);
            java.nio.file.Path tmp=java.nio.file.Files.createTempFile(overlay,"hr-offline-",".tmp");
            try {
                java.nio.file.Files.write(tmp,content);
                java.nio.file.Files.move(tmp,path,java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            } finally {java.nio.file.Files.deleteIfExists(tmp);}
        }
    }

    private static File findDirectory(File preferred, File appDirectory, File sharedStorage, Predicate<File> matches) {
        List<File> candidates = new ArrayList<>();
        candidates.add(preferred);
        candidates.addAll(sharedDirectories(sharedStorage));
        candidates.add(appDirectory);
        for (File candidate : candidates) {
            if (candidate != null && matches.test(candidate)) {
                return candidate;
            }
        }
        return null;
    }

    static List<String> missingArchives(File directory) {
        return missing(directory, REQUIRED);
    }

    static List<String> missingCoreArchives(File directory) {
        return missing(directory, CORE);
    }

    static List<String> missingDlcArchives(File directory) {
        return missing(directory, DLC);
    }

    private static List<String> missing(File directory, String[] names) {
        List<String> missing = new ArrayList<>();
        for (String name : names) {
            if (!hasData(new File(directory, name))) {
                missing.add(name);
            }
        }
        return missing;
    }

    private static boolean hasData(File archive) {
        if (!archive.isFile() || java.nio.file.Files.isSymbolicLink(archive.toPath())) {
            return false;
        }
        try (FileInputStream input = new FileInputStream(archive)) {
            return input.read() != -1;
        } catch (IOException | SecurityException inaccessible) {
            return false;
        }
    }
}
