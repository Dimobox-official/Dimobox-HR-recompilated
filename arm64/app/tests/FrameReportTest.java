package com.dimobox.hrrecomp;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

public final class FrameReportTest {
    private static void check(boolean value, String name) {
        if (!value) throw new AssertionError(name);
    }

    private static String row(int target, long us, int over, int cpu, int present) {
        return "[frames] n=120 target=" + target + " elapsed_us=" + us
            + " fps=999.00 median_us=8321 p95_us=18144 p99_us=18590 max_us=21956 over12_5=30 over20="
            + over + " cpu_us=" + cpu + " native_us=" + present + " pace_us=0 lock_us=1\n";
    }

    private static String read(Path file, String log) throws Exception {
        Files.write(file, log.getBytes(StandardCharsets.UTF_8));
        return FrameReport.read(file.toFile());
    }

    public static void main(String[] args) throws Exception {
        Path file = Files.createTempFile("frame-report-", ".txt");
        try {
            String normal = row(120, 1000000, 0, 3000, 2000);
            String low = row(120, 3000000, 60, 18500, 6000);
            String stream = "[stream] frame 1 reads 18 inflate 5.25 MiB peak textures 25\n"
                + "[stream] frame 2 reads 11 inflate 4.75 MiB peak textures 14\n";
            String invalid = "PrivateLocation\n[frames] n=120 target=120 elapsed_us=0 fps=0 over20=0\n"
                + row(120, 10000000, 121, 5000, 5000) + "[frames] n=120 target=120 elapsed_us=";
            String text = read(file, invalid);
            check(text.contains("нет замеров") && !text.contains("PrivateLocation"), "unusable input");
            text = read(file, "I HRReduxRecomp: " + normal + low + invalid);
            check(text.contains("4,0 с") && text.contains("60,0 FPS") && text.contains("25,0 % из 240"),
                "ratio of totals, not mean of reported FPS");
            check(!text.contains("серия") && !text.contains("PrivateLocation"), "isolated slow window");
            text = read(file, stream + low + low + normal + low);
            check(text.contains("ниже 96 FPS") && text.contains("6,0 с") && text.contains("10 МиБ")
                && text.contains("подготовку"), "longest consecutive dip and streaming");
            text = read(file, low + stream + low);
            check(!text.contains("серия"), "pause ends run");
            String blocked = row(0, 8000000, 120, 4000, 60000);
            text = read(file, blocked + blocked);
            check(text.contains("15,0 FPS") && text.contains("Без лимита") && text.contains("разрешение"),
                "uncapped slow presentation");
            text = read(file, row(30, 4000000, 120, 5000, 3000));
            check(text.contains("ожидаемо") && !text.contains("серия"), "intentional low cap");
        } finally {
            Files.deleteIfExists(file);
        }
        check(FrameReport.read(file.toFile()).contains("недоступен"), "missing log");
        System.out.println("FrameReport checks passed");
    }
}
