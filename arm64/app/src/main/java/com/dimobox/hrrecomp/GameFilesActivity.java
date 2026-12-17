package com.dimobox.hrrecomp;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.TextUtils;
import android.text.method.LinkMovementMethod;
import android.text.style.URLSpan;
import android.util.AtomicFile;
import android.widget.Button;
import android.widget.EditText;


import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.List;

public final class GameFilesActivity extends Activity {
    private static final String DIRECTORY_KEY = "gameDir";
    private static final int PICK_FOLDER = 2;
    private File sharedStorage;
    private File appDirectory;
    private SharedPreferences preferences;
    private AtomicFile activeDirectory;
    private TextView status;
    private EditText path;
    private Button checkRuntime, play, gameLog, probeLog;
    private File gameDirectory;
    private boolean verifying, resumed;
    private Button showRuntimeLog;
    private File executableDirectory;
    private Button prepare;
    private File prepareSource;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        appDirectory = getExternalFilesDir(null);
        sharedStorage = appDirectory != null ? appDirectory : getFilesDir();

        preferences = getSharedPreferences("hrrecomp", MODE_PRIVATE);
        activeDirectory = new AtomicFile(new File(getFilesDir(), "gamedir.txt"));

        TextView help = new TextView(this);
        help.setText("Выбери папку своей игры с архивами pc_arch_*.bin. Для кампании нужны восемь архивов, DLC можно добавить позже. "
                + "При импорте приложение копирует только игровые файлы. Подходящий hr.Win32.exe уже входит в APK.\n\n"
                + "Для прямого чтения скопируй файлы через USB в " + GameFiles.defaultDirectory(sharedStorage));
        help.setTextIsSelectable(true);

        status = new TextView(this);
        status.setTextIsSelectable(true);
        status.setAccessibilityLiveRegion(TextView.ACCESSIBILITY_LIVE_REGION_POLITE);

        Button browse = new Button(this);
        browse.setText("Выбрать папку на устройстве");
        browse.setOnClickListener(v -> {
            try {
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION), PICK_FOLDER);
            } catch (ActivityNotFoundException error) {
                notice("Системный выбор папки недоступен. Выбери готовый путь или введи свой.");
            }
        });
        Button locations = new Button(this);
        locations.setText("Готовые пути и импортированные файлы");
        locations.setOnClickListener(v -> choosePath());
        path = new EditText(this);
        path.setId(android.R.id.edit);
        path.setSingleLine(true);
        path.setHint("Полный путь к папке");
        File saved = preferredDirectory();
        showDirectory(saved != null ? saved : GameFiles.defaultDirectory(sharedStorage));

        Button save = new Button(this);
        save.setText("Сохранить папку");
        save.setOnClickListener(v -> saveDirectory());

        Button check = new Button(this);
        check.setText("Проверить снова");
        check.setOnClickListener(v -> checkFiles());

        play = new Button(this);
        play.setText("Запустить игру");
        play.setOnClickListener(v -> {
            File dir = gameDirectory;
            if (dir == null || verifying) return;
            new AlertDialog.Builder(this).setTitle("Запуск игры")
                .setMessage(label(dir) + "\n\nСборка 1.3 ARM64 экспериментальная. Перед запуском проверим SHA-256 исходного EXE. Если игра закроется, открой «Диагностика» и журнал игры.")
                .setPositiveButton("Запустить", (dialog, which) -> launch(dir))
                .setNegativeButton("Отмена", null).show();
        });
        Button frameReport = new Button(this);
        frameReport.setText("FPS последней игры");
        frameReport.setOnClickListener(v -> {
            frameReport.setEnabled(false);
            File log=gameLogFile();
            new Thread(()->{
                String data=FrameReport.read(log);
                runOnUiThread(()->{
                    frameReport.setEnabled(true);
                    if (isFinishing() || isDestroyed() || !resumed) return;
                    AlertDialog report=new AlertDialog.Builder(this).setTitle("FPS последней игры")
                        .setMessage(data).setPositiveButton("Закрыть",null).show();
                    TextView text=report.findViewById(android.R.id.message);
                    if(text!=null)text.setTextIsSelectable(true);
                });
            },"HR frame report").start();
        });
        gameLog = new Button(this);
        gameLog.setText("Журнал игры");
        gameLog.setOnClickListener(v -> showLog(gameLogFile(), "Журнал игры"));
        probeLog = new Button(this);
        probeLog.setText("Журнал пробы EXE");
        probeLog.setOnClickListener(v -> showLog(probeLogFile(), "Проба старта EXE"));

        Button checkInput = new Button(this);
        checkInput.setText("Проверить клавиатуру и мышь");
        checkInput.setOnClickListener(v -> startActivity(new Intent(this, InputCheckActivity.class)));

        Button checkGraphics = new Button(this);
        checkGraphics.setText("Проверить DXVK и Vulkan");
        checkGraphics.setOnClickListener(v -> startActivity(new Intent(this, DxvkCheckActivity.class)));

        checkRuntime = new Button(this);
        checkRuntime.setText("Проверить загрузку оригинального EXE");
        checkRuntime.setOnClickListener(v -> {
            if (executableDirectory != null) {
                Intent intent = new Intent(this, RuntimeCheckActivity.class);
                intent.putExtra(RuntimeCheckActivity.GAME_DIR, executableDirectory.getAbsolutePath());
                startActivity(intent);
            }
        });

        showRuntimeLog = new Button(this);
        showRuntimeLog.setText("Журнал загрузчика");
        showRuntimeLog.setOnClickListener(v -> showLog(runtimeLog(), "Журнал загрузчика"));

        prepare = new Button(this);
        prepare.setText("Подготовить файлы порта");
        prepare.setOnClickListener(v -> prepareFiles());

        launcher = new Launcher(this,this::showCredits);
        launcher.build(status,play,checkGraphics,checkRuntime,checkInput,frameReport,gameLog,probeLog,showRuntimeLog,
                new android.view.View[]{help,browse,locations,path,save,check,prepare});
    }

    private void prepareFiles() {
        File source = prepareSource;
        if (source == null || verifying) return;
        long bytes = 0;
        int count = 0;
        File[] entries = source.listFiles();
        if (entries != null) for (File file : entries) {
            if (file.isFile() && GameFiles.importable(file.getName()) && !file.getName().equals("hr.Win32.exe")) {
                bytes += file.length();
                count++;
            }
        }
        String size = android.text.format.Formatter.formatFileSize(this, bytes);
        String space = android.text.format.Formatter.formatFileSize(this, getFilesDir().getUsableSpace());
        new AlertDialog.Builder(this).setTitle("Подготовка файлов порта")
            .setMessage("Версия: " + GameFiles.describeBuild(source) + ".\nАрхивы совместимы с портом, но EXE этой сборки "
                    + "отличается от той, из которой собран порт. Будет использован встроенный EXE 1.1.3.0.\n\n"
                    + "Архивов — " + count + "\nРазмер — " + size + "\nСвободно — " + space
                    + "\n\nИсходные файлы останутся на месте.")
            .setPositiveButton("Подготовить", (dialog, which) -> copyFromPath(source))
            .setNegativeButton("Отмена", null).show();
    }

    private void copyFromPath(File source) {
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle("Копирование файлов")
                .setMessage("Подготовка…").setCancelable(false).setNegativeButton("Отмена", null).show();
        Thread worker = new Thread(() -> {
            File destination = null;
            boolean complete = false;
            try {
                destination = java.nio.file.Files.createTempDirectory(getFilesDir().toPath(), "hr-import-").toFile();
                byte[] buffer = new byte[1024 * 1024];
                long total = 0;
                File[] entries = source.listFiles();
                if (entries == null) throw new IOException("Папка недоступна: " + source);
                for (File file : entries) {
                    if (!file.isFile() || !GameFiles.importable(file.getName()) || file.getName().equals("hr.Win32.exe")) continue;
                    final long shown = total;
                    runOnUiThread(() -> {
                        if (dialog.isShowing()) dialog.setMessage(file.getName() + "\n"
                                + android.text.format.Formatter.formatFileSize(this, shown));
                    });
                    try (java.io.FileInputStream input = new java.io.FileInputStream(file);
                         FileOutputStream output = new FileOutputStream(new File(destination, file.getName()))) {
                        int n;
                        while ((n = input.read(buffer)) != -1) {
                            if (Thread.currentThread().isInterrupted()) throw new IOException("Копирование отменено.");
                            output.write(buffer, 0, n);
                            total += n;
                        }
                    }
                }
                runOnUiThread(() -> {
                    if (dialog.isShowing()) dialog.setMessage("hr.Win32.exe (встроенный)");
                });
                GameTree.extractBundledExe(this, destination);
                if (!new File(destination, ".ready").createNewFile()) throw new IOException("Не удалось сохранить импорт.");
                complete = true;
                final File dir = destination;
                getSharedPreferences("hrrecomp", MODE_PRIVATE).edit().putString(DIRECTORY_KEY, dir.getPath()).apply();
                runOnUiThread(() -> {
                    if (!isDestroyed() && !isFinishing()) {
                        dialog.dismiss();
                        select(dir);
                    }
                });
            } catch (IOException | RuntimeException error) {
                if (!complete && destination != null) {
                    File[] left = destination.listFiles();
                    if (left != null) for (File file : left) file.delete();
                    destination.delete();
                }
                runOnUiThread(() -> {
                    if (!isDestroyed() && !isFinishing()) {
                        dialog.dismiss();
                        notice("Не удалось скопировать файлы. Разреши чтение общих папок или используй «Выбрать папку на устройстве».\n"
                                + error.getLocalizedMessage());
                    }
                });
            }
        }, "HR prepare");
        dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v -> {
            worker.interrupt();
            v.setEnabled(false);
        });
        worker.start();
    }

    private Launcher launcher;

    @Override public void onBackPressed() {
        if (launcher != null && launcher.current != 0) launcher.show(0);
        else super.onBackPressed();
    }
    private void showCredits() {
        String text = "Автор порта — Dimobox\n"
                + "GitHub проекта · Telegram · YouTube\n\n"
                + "Оригинальная игра — Flying Wild Hog\n"
                + "Hard Reset Redux в Steam";
        SpannableString links = new SpannableString(text);
        addLink(links, "GitHub проекта", "https://github.com/Dimobox-official/Dimobox-HR-recompilated");
        addLink(links, "Telegram", "https://t.me/dimobox_official");
        addLink(links, "YouTube", "https://www.youtube.com/@dimabox_tests");
        addLink(links, "Hard Reset Redux в Steam", "https://store.steampowered.com/app/407810/Hard_Reset_Redux/");
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("О порте")
                .setMessage(links)
                .setPositiveButton("Закрыть", null)
                .show();
        TextView message = dialog.findViewById(android.R.id.message);
        if (message != null) {
            message.setMovementMethod(LinkMovementMethod.getInstance());
        }
    }

    private File runtimeLog() {
        return new File(new File(getFilesDir(), RuntimeCheckActivity.DATA_DIR), RuntimeCheckActivity.LOG_NAME);
    }

    private File probeLogFile() {
        return new File(new File(getFilesDir(), "entry-probe"), RuntimeCheckActivity.LOG_NAME);
    }

    private File gameLogFile() {
        return new File(new File(getFilesDir(), "game-data"), RuntimeCheckActivity.LOG_NAME);
    }

    private void launch(File dir) {
        verifying = true;
        play.setEnabled(false);
        play.setText("Проверяю версию EXE…");
        new Thread(() -> {
            String result;
            try {
                result=GameFiles.verifyExe(dir);
            } catch (IOException | SecurityException error) {
                result="Не удалось прочитать hr.Win32.exe. Выбери папку заново или импортируй её.\n"+error.getMessage();
            }
            if(result==null) {
                try {
                    GameFiles.configureDisplay(gameLogFile().getParentFile(),
                        getSharedPreferences("renderer",0).getBoolean("offline",true),
                        GameRefresh.smooth(getSharedPreferences("renderer",0)) ? "smooth60"
                            : getSharedPreferences("renderer",0).getString("videoProfile","fast"),
                        getSharedPreferences("renderer",0).getBoolean("lampBind",true));
                    try {
                        String status=MenuGlass.prepare(dir,gameLogFile().getParentFile(),
                              getSharedPreferences("renderer",0).getBoolean("menuGlassFix",true));
                        android.util.Log.i("HRMenu","Menu glass "+status);
                    } catch(IOException | SecurityException issue) {
                        android.util.Log.w("HRMenu","Could not prepare optional menu overlay",issue);
                    }
                } catch(IOException | SecurityException error) {
                    result="Не удалось подготовить настройки запуска. "+error.getMessage();
                }
            }
            final String failure=result;
            runOnUiThread(() -> {
                if (isDestroyed() || isFinishing()) return;
                verifying = false;
                play.setText("Запустить игру");
                checkFiles();
                if (failure!=null || !dir.equals(gameDirectory)) {
                    String message=(failure!=null?failure:"Папка игры изменилась или архивы стали недоступны.")+"\n"+dir;
                    launcher.show(1);
                    status.setText(message);
                    if(resumed)notice(message);
                    return;
                }
                if (!resumed) return;
                android.content.SharedPreferences prefs=getSharedPreferences("renderer",0);
                boolean intro=prefs.getBoolean("intro",true) && !prefs.getString("args","").contains("-nostartupmovies");
                Intent intent = new Intent(this, DxvkCheckActivity.class);
                intent.putExtra(DxvkCheckActivity.SHOW_STARTUP_VIDEO, intro);
                intent.putExtra(RuntimeCheckActivity.GAME_DIR, dir.getAbsolutePath());
                launchLogTime=gameLogFile().lastModified();
                awaitingGame=true;
                startActivity(intent);
            });
        }, "HR SHA-256").start();
    }

    private void showLog(File file, String title) {
        String text;
        try {
            text = RuntimeCheckActivity.readLog(file);
        } catch (IOException error) {
            text = "Журнал пока недоступен.";
        }
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle(title)
                .setMessage(text).setPositiveButton("Закрыть", null).show();
        TextView message = dialog.findViewById(android.R.id.message);
        if (message != null) message.setTextIsSelectable(true);
    }

    private static void addLink(SpannableString text, String label, String url) {
        int start = text.toString().indexOf(label);
        text.setSpan(new URLSpan(url), start, start + label.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }

    private boolean awaitingGame;
    private long launchLogTime;
    private void reportExit() {
        File log=gameLogFile();
        if (!log.isFile() || log.lastModified()==launchLogTime) return;
        try {
            String tail=RuntimeCheckActivity.readLog(log);
            int start=tail.lastIndexOf("[void] FATAL:");
            if (start<0) return;
            int end=tail.indexOf('\n',start);
            String reason=tail.substring(start+13,end<0?tail.length():end).trim();
            String explanation=reason.contains("steam_api.dll!")?
                "Проверка EXE пройдена. Запуск остановлен на вызове Steam API, который пока не поддерживается портом.":
                "Проверка EXE пройдена. Ошибка при выполнении кода игры.";
            new AlertDialog.Builder(this).setTitle("Игра остановлена").setMessage(explanation+"\n\n"+reason)
                .setPositiveButton("Закрыть",null)
                .setNeutralButton("Журнал игры",(dialog,which)->showLog(log,"Журнал игры")).show();
        } catch(IOException ignored) {}
    }
    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        checkFiles();
        if(awaitingGame){awaitingGame=false;reportExit();}
    }

    @Override protected void onPause() {
        resumed = false;
        super.onPause();
    }

    private File preferredDirectory() {
        String saved = preferences.getString(DIRECTORY_KEY, "");
        return saved.isEmpty() ? null : new File(saved);
    }

    private void notice(String text) {
        new AlertDialog.Builder(this).setMessage(text).setPositiveButton("ОК", null).show();
    }

    private boolean imported(File dir) {
        return dir != null && getFilesDir().equals(dir.getParentFile())
                && dir.getName().startsWith("hr-import-") && new File(dir,".ready").isFile();
    }

    private String label(File dir) {
        if (imported(dir)) return "Импорт · " + android.text.format.DateFormat.format("dd.MM.yyyy HH:mm", dir.lastModified());
        if (dir.equals(appDirectory)) return "Папка приложения";
        return dir.getAbsolutePath();
    }

    private void showDirectory(File dir) {
        path.setHint(imported(dir) ? label(dir) : "Полный путь к папке");
        path.setText(imported(dir) ? "" : dir.getAbsolutePath());
    }

    private void select(File dir) {
        preferences.edit().putString(DIRECTORY_KEY, dir.getAbsolutePath()).apply();
        showDirectory(dir);
        checkFiles();
    }

    private void choosePath() {
        List<File> dirs = GameFiles.sharedDirectories(sharedStorage);
        File[] imported = getFilesDir().listFiles(file -> file.isDirectory() && file.getName().startsWith("hr-import-")
                && new File(file, ".ready").isFile());
        int common = dirs.size();
        if (imported != null) java.util.Collections.addAll(dirs, imported);
        String[] names = new String[dirs.size()];
        for (int i=0; i<dirs.size(); i++) {
            File dir = dirs.get(i);
            names[i] = i < common ? dir.getPath().substring(sharedStorage.getPath().length() + 1)
                    : "Импорт · " + android.text.format.DateFormat.format("dd.MM.yyyy HH:mm", dir.lastModified());
        }
        new AlertDialog.Builder(this).setTitle("Папки игры")
            .setItems(names, (dialog, index) -> select(dirs.get(index)))
            .setNegativeButton("Отмена", null).show();
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == ModMenu.PICK) {
            if (result == RESULT_OK && data != null && data.getData() != null)
                launcher.mods.imported(data.getData());
            return;
        }
        if (request != PICK_FOLDER || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        new Thread(() -> {
            try {
                GameTree tree = GameTree.open(this, uri, Environment.getExternalStorageDirectory());
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    if (tree.direct != null && GameFiles.exeSizeMatches(tree.direct)) {
                        select(tree.direct);
                        return;
                    }
                    String size = android.text.format.Formatter.formatFileSize(this, tree.bytes);
                    String space = android.text.format.Formatter.formatFileSize(this, getFilesDir().getUsableSpace());
                    String exeNote = tree.direct != null
                            ? "EXE этой версии (" + GameFiles.describeBuild(tree.direct) + ") отличается от сборки порта. "
                                + "Архивы совместимы — будет добавлен встроенный EXE порта.\n\n"
                            : "Выбранные архивы будут скопированы "
                                + "в хранилище приложения.\n\n";
                    new AlertDialog.Builder(this).setTitle("Импорт папки")
                        .setMessage(exeNote + "Файлов — " + tree.files.size()
                                + "\nРазмер — " + (tree.unknown ? "не менее " : "") + size
                                + "\nСвободно — " + space + "\n\nИсходные файлы останутся на месте.")
                        .setPositiveButton("Импортировать", (dialog, which) -> importTree(tree))
                        .setNegativeButton("Отмена", null).show();
                });
            } catch (IOException | RuntimeException error) {
                runOnUiThread(() -> {
                    if (!isFinishing() && !isDestroyed()) notice("Папка недоступна. " + error.getLocalizedMessage());
                });
            }
        }, "HR folder").start();
    }

    private void importTree(GameTree tree) {
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle("Копирование файлов")
                .setMessage("Подготовка…").setCancelable(false).setNegativeButton("Отмена", null).show();
        Thread worker = new Thread(() -> {
            try {
                File dir = tree.copy(this, getFilesDir(), (name, bytes) -> runOnUiThread(() -> {
                    if (dialog.isShowing()) dialog.setMessage(name + "\n" +
                            android.text.format.Formatter.formatFileSize(this, bytes));
                }));
                getSharedPreferences("hrrecomp", MODE_PRIVATE).edit().putString(DIRECTORY_KEY, dir.getPath()).apply();
                runOnUiThread(() -> {
                    if (!isDestroyed() && !isFinishing()) {
                        dialog.dismiss();
                        select(dir);
                    }
                });
            } catch (IOException | RuntimeException error) {
                runOnUiThread(() -> {
                    if (!isDestroyed() && !isFinishing()) {
                        dialog.dismiss();
                        notice("Импорт не завершён. " + error.getLocalizedMessage());
                    }
                });
            }
        }, "HR import");
        dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v -> {
            worker.interrupt();
            v.setEnabled(false);
        });
        worker.start();
    }

    private void saveDirectory() {
        if (path.getText().toString().trim().isEmpty() && imported(preferredDirectory())) {
            checkFiles();
            return;
        }
        File directory = new File(path.getText().toString().trim());
        if (!directory.isAbsolute()) {
            path.setError("Укажи полный путь, начиная с /");
            return;
        }
        select(directory);
    }

    private void checkFiles() {
        File preferred = preferredDirectory();
        gameDirectory = GameFiles.findGame(preferred, appDirectory, sharedStorage);
        prepareSource = null;
        if (gameDirectory != null && !GameFiles.exeSizeMatches(gameDirectory)) {
            prepareSource = gameDirectory;
            gameDirectory = null;
        }
        play.setEnabled(gameDirectory != null && !verifying);
        launcher.ready(gameDirectory != null);
        prepare.setVisibility(prepareSource != null ? Button.VISIBLE : Button.GONE);
        probeLog.setVisibility(probeLogFile().isFile() ? Button.VISIBLE : Button.GONE);
        gameLog.setVisibility(gameLogFile().isFile() ? Button.VISIBLE : Button.GONE);
        File found = gameDirectory != null ? gameDirectory : GameFiles.find(preferred, appDirectory, sharedStorage);
        if(gameDirectory==null && prepareSource==null && found!=null) {
            prepareSource=found;
            prepare.setVisibility(Button.VISIBLE);
        }
        executableDirectory = gameDirectory != null ? gameDirectory : GameFiles.findOriginalExecutable(preferred, appDirectory, sharedStorage);
        checkRuntime.setEnabled(executableDirectory != null);
        showRuntimeLog.setVisibility(runtimeLog().isFile() ? Button.VISIBLE : Button.GONE);
        try {
            writeActiveDirectory(found);
        } catch (IOException error) {
            status.setText("Не удалось записать путь для запуска: " + error.getLocalizedMessage());
            return;
        }

        String message = found == null ? "Игровые архивы не найдены." : "Архивы доступны:\n" + label(found);
        if (executableDirectory != null)
            message += "\n\nEXE доступен в " + label(executableDirectory) + " · " + GameFiles.describeBuild(executableDirectory);
        File requested = preferred == null ? GameFiles.defaultDirectory(sharedStorage) : preferred;
        if (found == null || (preferred != null && !preferred.equals(found))) {
            List<String> missing = GameFiles.missingCoreArchives(requested);
            if (!missing.isEmpty()) message += "\n\nНе удалось прочитать в " + label(requested) + ":\n" + TextUtils.join("\n", missing);
        }
        if (found != null) {
            List<String> dlc = GameFiles.missingDlcArchives(found);
            if (!dlc.isEmpty()) message += "\n\nDLC-архива нет (" + dlc.size() + " из 9) — дополнительные режимы могут быть недоступны.";
        }
        if (prepareSource != null)
            message += "\n\nДля этих архивов нажми «Подготовить файлы порта». Будет создана копия со встроенным EXE.";
        else if (gameDirectory == null) message += "\n\nВыбери папку своей игры в системном проводнике.";
        status.setText(message);
    }

    private void writeActiveDirectory(File directory) throws IOException {
        if (directory == null) {
            activeDirectory.delete();
            return;
        }
        FileOutputStream output = activeDirectory.startWrite();
        try {
            output.write(directory.getAbsolutePath().getBytes(StandardCharsets.UTF_8));
            activeDirectory.finishWrite(output);
        } catch (IOException error) {
            activeDirectory.failWrite(output);
            throw error;
        }
    }

}
