# Dimobox HR Recompilated

Порты и моды для **Hard Reset Redux** от Dimobox. Для кампании нужна своя копия игры. Файлы игры в сборки не включены.

| Что запустить | Скачать | Как начать |
| --- | --- | --- |
| **ПК** · мод для оригинальной игры | [Windows x64 · 0.6.16](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/original-mods-v0.6.16/Dimobox-HR-Mods-0.6.16-Windows-x64.zip) | Распакуй рядом с `hr.x64.exe` и открой `Dimobox-HR-Mods.exe` |
| **VR** · Quest Touch и OpenXR | [Тот же ZIP · 0.6.16](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/original-mods-v0.6.16/Dimobox-HR-Mods-0.6.16-Windows-x64.zip) | Включи Quest Link или SteamVR с OpenXR и запусти `Start-HR-Mods-VR.bat` |
| **Android** · Recompilated | [APK · ARM64 · 1.3.12](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/v1.3.12/HardReset-ARM64-1.3.12.apk) | [Как импортировать EXE и архивы Steam 1.1.3.0](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/v1.3.12) |
| **Android** · Dimobox Engine | [APK · ARM64 · Beta 44](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta44-android/DimoboxHRRedux_beta44_arm64_debug.apk) | Установи APK и выбери папку с архивами игры |
| **ПК** · Dimobox Engine | [Windows x64 · Beta 44](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta44-android/DimoboxHRRedux_PC_beta44.zip) | Распакуй архив и открой `DimoboxHRRedux.exe` |

**[Как написать свой мод с ИИ](MODDING-RU.md)** · [Пример оружия для ПК и VR](examples/TwinShot.nut) · [Пример пакета Android](examples/hr_status)

## ПК и VR

Мод использует установленную **Steam-версию** Hard Reset Redux. Оставь Steam запущенным. GOG в 0.6.16 не поддерживается. Для ПК и VR достаточно один раз распаковать общий архив.

- **F3** открывает «Моды». Можно включить песочницу, оружие Half-Life 2 и свои скрипты. Настройки ПК и VR раздельные.
- **F4** открывает «Карты». Выбери песочницу на Dimobox Engine или попробуй экспериментальный режим на движке Redux. Для импорта карт нужны локальные файлы Garry’s Mod. Оружие использует совместимые ресурсы Half-Life 2 или Garry’s Mod.
- В 0.6.16 исправлены мерцание стен на Construct и пропадающая вдали трава на Flatgrass. При обновлении карты пересобираются автоматически.
- В песочнице Redux открой раздел «Вырезанное» через F4 на ПК или L3 в VR. Там 17 тестовых и старых вариантов, включая пять окрасок «Гориллы» и девять адаптированных зомби.
- Физган Garry’s Mod выбирается клавишей P или через сектор PHYS в VR. Гравипушка притягивает предметы по лучу контроллера. Лом и электродубинка в VR наносят урон при взмахе без нажатия курка.
- В арсенале есть 25 вариантов оружия из установленной Modern Warfare 3 (2011) x64. Для импорта нужен базовый набор HL2 и файлы режима «Выживание» MW3. Включи Half-Life 2 в меню «Моды». На ПК нажимай запятую или точку. В VR удерживай Y и переключай страницы нажатием L3.
- Вне колеса оружия L3 открывает спавн-меню поверх стереосцены. В бою прицел заменён лазером от оружия. Вступление идёт в режиме кинотеатра. У терминала Y открывает HUD улучшений. На запястье появились отдельные метки врагов и опыта.

[Релиз 0.6.16](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/original-mods-v0.6.16) · [Управление и установка](Dimobox-HR-Mods/HRVR_Original/MODS-RU.md) · [Исходники мода](Dimobox-HR-Mods) · [Сборка](Dimobox-HR-Mods/HRVR_Original/BUILD-RU.md)

## Dimobox Engine · Beta 44

В терминале появились 14 покупок для костюма, включая радар врагов и опыта. В песочнице доступны 36 вариантов противников и боссов. Обновлены спринт, звуки и эффекты рывков.

[Android ARM64](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta44-android/DimoboxHRRedux_beta44_arm64_debug.apk) · [Windows x64](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta44-android/DimoboxHRRedux_PC_beta44.zip) · [Релиз и контрольные суммы](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/beta44-android)

[Управление и изменения](Dimobox-Engine/BETA44.md) · [Исходники и сборка](Dimobox-Engine) · [Лицензия движка](Dimobox-Engine/LICENSE) · [Сторонние компоненты](Dimobox-Engine/THIRD-PARTY-NOTICES.md)

[Предыдущая Beta 42 для Windows x86, Ubuntu и macOS](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/beta42-android)

## Recompilated · Android ARM64

[Релиз 1.3.12](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/v1.3.12) · [Платформенный код](arm64) · [Тесты](verify.py)

### Установка Recompilated 1.3.12

Нужны Android 8 или новее, ARM64, системный Vulkan и собственная Steam-копия Hard Reset Redux 1.1.3.0. В APK есть игровая логика, переведённая в ARM64, и лаунчер. Windows EXE и архивы игры нужно взять из своей установки. Исполняемый файл GOG с этим ядром несовместим.

1. Установи [HardReset-ARM64-1.3.12.apk](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/v1.3.12/HardReset-ARM64-1.3.12.apk). Если на устройстве уже есть 1.3.11 с импортированными данными, обнови поверх неё. При успешной проверке файлов повторный импорт не нужен.
2. Для первой установки скопируй на телефон в одну папку **hr.Win32.exe** и восемь архивов из папки игры на ПК. Сохрани имена файлов.

```text
hr.Win32.exe
pc_arch_level11.bin
pc_arch_level2.bin
pc_arch_low3.bin
pc_arch_low3b.bin
pc_arch_low4.bin
pc_arch_mid1.bin
pc_arch_mid3.bin
pc_arch_scripts.bin
```

3. В лаунчере открой «Файлы» → «Выбрать папку на устройстве». Подтверди импорт и дождись проверки. Лаунчер проверяет SHA-256 файла EXE до копирования больших архивов. Девять архивов DLC необязательны. При импорте в закрытое хранилище потребуется место для копии.
4. Нажми «Запустить игру». Для подключения мода выбери «Импортировать мод» и укажи ZIP с `mod.ini` и папкой `data`. Включить можно один пакет. [Инструкция для модов](https://github.com/Dimobox-official/Dimobox-HR-recompilated/blob/main/MODDING-RU.md#android-recomp).

Для **Construct и Flatgrass на Android** используй [Dimobox Engine Beta 42](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/beta42-android) и [импорт карт из своей копии Garry’s Mod](https://github.com/Dimobox-official/Dimobox-HR-recompilated/blob/main/Dimobox-Engine/pc/tools/SANDBOX_MAPS.md). В Recompilated 1.3.12 нет меню карт и оружия из мода для ПК и VR.

### Проверка исходников

Для платформенного кода Recompilated доступны автономные тесты на компьютере. Для них не нужны Android, данные игры или аккаунт Steam. Полная сборка APK зависит от локальных компонентов, перечисленных ниже.

Для проверки нужны Python 3.10+ и Clang с поддержкой C++17. Дополнительные тесты Java запускаются с JDK 11 или новее. Из корня репозитория выполните

```sh
python verify.py
```

Можно указать путь к Clang и корневую папку JDK. Пример для PowerShell

```powershell
python verify.py --cc clang.exe --jdk "$env:JAVA_HOME"
```

Скрипт собирает временные тестовые программы, запускает их и удаляет временные файлы. Проверяются интервалы кадров, переключение профилей освещения и работа подсказок контроллера. С JDK дополнительно проверяются касания в меню, пропуск роликов, переход к управлению, геймпады, отчёт о кадрах, выбор профиля и пропорции сцены на 16 размерах экрана.

### Возможности версии 1.3.11, сохранённые в 1.3.12

- В локальной сборке после вступления сразу открывается главное меню. Первое касание выбирает пункт. Подтверждение на экране загрузки сохранено.
- В разделе «Графика» появился профиль **«Плавность 60 FPS»**. Лаунчер предлагает его по умолчанию для POCO F6 Pro и Snapdragon 8 Gen 2. Сцена рендерится с высотой 540 пикселей или 480 при таком ручном выборе. Профиль можно отключить и вернуться к своим настройкам.
- В разделе «Диагностика» доступен [отчёт о кадрах](arm64/app/src/main/java/com/dimobox/hrrecomp/FrameReport.java). Он показывает среднюю частоту, долю кадров дольше 20 мс и длительные просадки по журналу последней игры. Для расчёта нужен хотя бы один полный блок из 120 кадров.
- Встроены изменения 1.3.10. Профиль освещения применяется уже во время подготовки сцены. Оптимизированы проверка видимости, поиск в таблицах скриптов и декодирование MP2.

60 FPS — цель профиля. Проверка на POCO F6 Pro пока не проводилась. В локальной сборке на тестовом планшете средняя частота по журналу на первой улице составила 58,2 FPS за 22,7 секунды. Это короткий замер с подгрузкой ресурсов.

### Состав публикации

| Папка | Содержимое |
| --- | --- |
| [app](arm64/app/src/main/java/com/dimobox/hrrecomp) | Лаунчер, обработка ввода, выбор частоты экрана, установка модов |
| [runtime](arm64/runtime/src) | Адаптеры Android, графики и загрузки ресурсов, измерение времени кадра |
| [audio](arm64/audio) | Мост к аудиоподсистеме, генераторы и проверки вызовов |
| [core](arm64/core) | Компиляция подготовленных модулей ARM64 и выбор ядер процессора |
| [tests](arm64/tests) | Тесты, в том числе сравнения с локальной трансляцией оригинальных функций |

### Границы публикации

Recompilated 1.3.12 работает с данными Steam 1.1.3.0. Игровая логика исполняется на ARM64. Графический слой использует DXVK Native и системный Vulkan. Настройка 120 FPS задаёт целевую частоту. Время загрузки и частота кадров зависят от устройства, уровня и режима графики.

Для полной сборки нужны локальная копия игры, сгенерированные модули трансляции и диспетчеризации, таблицы ресурсов и звука, файлы совместимости Win32, зависимости SDL и DXVK Native, Android SDK и NDK, а также локальная обвязка сборки. В дереве исходников нет сгенерированных модулей игры, её архивов и ключей подписи. Готовый APK в релизе содержит скомпилированный код ARM64. Скрипты разработчика в подпапках предполагают наличие этих зависимостей.

При сообщении об ошибке укажите устройство, версию Android, настройки графики, уровень и действия для воспроизведения. Не прикладывайте архивы игры, ключи или персональные данные.

---

This repository includes the Android ARM64 port, Dimobox Engine and the Windows PC/VR mod. The Recompilated 1.3.12 APK includes the translated ARM64 runtime. Import hr.Win32.exe from Steam 1.1.3.0 and the eight campaign archives on first launch. Run `python verify.py` with Clang, optionally adding `--jdk` with your JDK path. A full game build requires the private translation workspace, local dependencies and an original game installation. The Windows executable, game archives and signing credentials are excluded.
