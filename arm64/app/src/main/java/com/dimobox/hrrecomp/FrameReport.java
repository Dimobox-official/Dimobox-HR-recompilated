package com.dimobox.hrrecomp;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Present intervals in complete gameplay windows, independent of display refresh. */
final class FrameReport {
    private static final Locale RU = new Locale("ru");
    private static final Pattern WINDOW = Pattern.compile(
        "\\[frames\\] n=(\\d{1,5}) target=(\\d{1,3}) elapsed_us=(\\d{1,12}) .*?\\bover20=(\\d{1,5})(?: |$)");
    private static final Pattern TIMES = Pattern.compile(
        "\\bcpu_us=(\\d{1,9}) native_us=(\\d{1,9})(?: |$)");
    private static final Pattern STREAM = Pattern.compile(
        "\\[stream\\] frame (\\d{1,9}) reads \\d+ inflate (\\d{1,6}(?:[.,]\\d{1,3})?) MiB");
    private long frames, elapsed, slow, run, longest, cpu, present;
    private int limit, runWindows, threshold;
    private double entryMiB, slowEntryMiB;

    static String read(File log) {
        if (log == null) return "Журнал игры пока недоступен.";
        FrameReport report = new FrameReport();
        try (BufferedReader in = new BufferedReader(new InputStreamReader(
                new FileInputStream(log), StandardCharsets.UTF_8))) {
            String line;
            while ((line = in.readLine()) != null) report.accept(line);
        } catch (IOException | SecurityException ignored) {
            return "Журнал игры пока недоступен. Запусти игру и войди на уровень.";
        }
        return report.summary();
    }

    private void resetRun() {
        run = 0;
        runWindows = 0;
    }

    private void accept(String line) {
        if (line.contains("[stream]")) {
            Matcher s = STREAM.matcher(line);
            if (s.find()) {
                int frame = Integer.parseInt(s.group(1));
                if (frame == 1) {
                    // A menu, pause or new level breaks consecutive gameplay windows.
                    resetRun();
                    entryMiB = 0;
                }
                if (frame <= 120) entryMiB += Double.parseDouble(s.group(2).replace(',', '.'));
            }
            return;
        }
        if (!line.contains("[frames]")) return;
        Matcher m = WINDOW.matcher(line);
        if (!m.find()) return;
        int n = Integer.parseInt(m.group(1));
        int target = Integer.parseInt(m.group(2));
        long us = Long.parseLong(m.group(3));
        int over = Integer.parseInt(m.group(4));
        if (n == 0 || us == 0 || over > n || us < 20000L * over) return;
        frames += n;
        elapsed += us;
        slow += over;
        if (target != limit) resetRun();
        limit = target;
        // Compare whole windows at 80% of the requested cap, or 60 FPS uncapped.
        int floor = (limit > 0 ? limit : 60) * 4 / 5;
        if (n * 1000000L < floor * us) {
            run += us;
            runWindows++;
            if (runWindows >= 2 && run > longest) {
                longest = run;
                threshold = floor;
            }
            slowEntryMiB = Math.max(slowEntryMiB, entryMiB);
            Matcher times = TIMES.matcher(line);
            if (times.find()) {
                cpu += n * Long.parseLong(times.group(1));
                present += n * Long.parseLong(times.group(2));
            }
        } else resetRun();
        entryMiB = 0;
    }

    private String summary() {
        if (frames == 0) return "Пока нет замеров. Поиграй на уровне хотя бы 120 кадров и вернись в лаунчер.";
        String text = String.format(RU, "За %.1f с игры в среднем %.1f FPS. %s\nДольше 20 мс — %.1f %% из %d кадров.",
            elapsed / 1e6, frames * 1e6 / elapsed, limit > 0 ? "Лимит " + limit + " FPS." : "Без лимита.",
            slow * 100.0 / frames, frames);
        if (limit > 0 && limit < 50)
            text += " При таком лимите это ожидаемо.";
        if (longest > 0)
            text += String.format(RU, "\nСамая долгая серия замеров ниже %d FPS длилась %.1f с.", threshold, longest / 1e6);
        if (slowEntryMiB >= 8)
            text += String.format(RU, "\nВо время просадки при входе на уровень распаковано %.0f МиБ данных.", slowEntryMiB);
        if (longest > 0 && present > 1.5 * cpu)
            text += "\nВ медленных кадрах больше времени занимал вывод изображения. Попробуй снизить разрешение.";
        else if (longest > 0 && cpu > 1.5 * present)
            text += "\nБольше времени уходило на подготовку кадров. Попробуй профиль «Скорость» и меньший лимит FPS.";
        else if (slowEntryMiB >= 8)
            text += "\nСравни с повторным запуском того же уровня.";
        return text;
    }
}
