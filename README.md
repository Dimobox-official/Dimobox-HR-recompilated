# Dimobox HR Recompilated

Порты и моды для **Hard Reset Redux** от Dimobox. Для кампании нужна своя копия игры. Файлы игры в сборки не включены.

| Что запустить | Скачать | Как начать |
| --- | --- | --- |
| **ПК** · мод для оригинальной игры | [Windows x64 · 0.6.1](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/original-mods-v0.6.1/Dimobox-HR-Mods-0.6.1-Windows-x64.zip) | Распакуй рядом с `hr.x64.exe` и открой `Dimobox-HR-Mods.exe` |
| **VR** · Quest Touch и OpenXR | [Тот же ZIP · 0.6.1](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/original-mods-v0.6.1/Dimobox-HR-Mods-0.6.1-Windows-x64.zip) | Включи Quest Link или SteamVR с OpenXR и запусти `Start-HR-Mods-VR.bat` |
| **Android** · Dimobox Engine | [APK · ARM64 · Beta 42](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux_beta42_arm64_debug.apk) | Установи APK и выбери папку с архивами игры |
| **Android** · Recompilated | [Исходники 1.3.11](https://github.com/Dimobox-official/Dimobox-HR-recompilated/archive/refs/tags/v1.3.11.zip) | Платформенный код и тесты. APK этой версии в релизе нет |

**[Как написать свой мод с ИИ](MODDING-RU.md)** · [Пример оружия для ПК и VR](examples/TwinShot.nut) · [Пример пакета Android](examples/hr_status)

## ПК и VR

Мод использует установленную **Steam-версию** Hard Reset Redux. Оставь Steam запущенным. GOG в 0.6.1 не поддерживается. Для ПК и VR достаточно один раз распаковать общий архив.

- **F3** открывает «Моды». Можно включить песочницу, оружие Half-Life 2 и свои скрипты. Настройки ПК и VR раздельные.
- **F4** открывает «Карты». Выбери песочницу на Dimobox Engine или попробуй экспериментальный режим на движке Redux. Для импорта карт нужны локальные файлы Garry’s Mod. Оружие использует совместимые ресурсы Half-Life 2 или Garry’s Mod.
- В 0.6.1 кнопки «Моды» и «Карты» стали на 15% меньше. Области нажатия мышью и указкой изменены вместе с кнопками. Поддержка VR проверена программно, теста в физическом шлеме пока не было.

[Релиз 0.6.1](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/original-mods-v0.6.1) · [Управление и установка](Dimobox-HR-Mods/HRVR_Original/MODS-RU.md) · [Исходники мода](Dimobox-HR-Mods) · [Сборка](Dimobox-HR-Mods/HRVR_Original/BUILD-RU.md)

## Dimobox Engine · Beta 42

В песочнице появились джип, дождь, снег и гроза. Исправлена ориентация багги и аэролодки. Во время грозы есть вспышки. Обычный дождь можно включить отдельно.

[Android ARM64](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux_beta42_arm64_debug.apk) · [Windows x64](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux_PC_beta42.zip) · [Windows x86](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux_x86_beta42.zip) · [Ubuntu 24.04](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux-ubuntu-24.04_beta42.tar.gz) · [macOS 15](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/download/beta42-android/DimoboxHRRedux-macos-15_beta42.tar.gz)

[Релиз Beta 42 и контрольные суммы](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/beta42-android) · [Что изменилось](Dimobox-Engine/BETA42.md) · [Исходники и сборка](Dimobox-Engine) · [Лицензия движка](Dimobox-Engine/LICENSE) · [Сторонние компоненты](Dimobox-Engine/THIRD-PARTY-NOTICES.md)

## Recompilated · Android ARM64

[Релиз 1.3.11](https://github.com/Dimobox-official/Dimobox-HR-recompilated/releases/tag/v1.3.11) · [Платформенный код](arm64) · [Тесты](verify.py)

Для платформенного кода Recompilated доступны автономные тесты на компьютере. Для них не нужны Android, данные игры или аккаунт Steam. Полная сборка APK зависит от локальных компонентов, перечисленных ниже.

### Быстрый старт

Для проверки нужны Python 3.10+ и Clang с поддержкой C++17. Дополнительные тесты Java запускаются с JDK 11 или новее. Из корня репозитория выполните

```sh
python verify.py
```

Можно указать путь к Clang и корневую папку JDK. Пример для PowerShell

```powershell
python verify.py --cc clang.exe --jdk "$env:JAVA_HOME"
```

Скрипт собирает временные тестовые программы, запускает их и удаляет временные файлы. Проверяются интервалы кадров, переключение профилей освещения и работа подсказок контроллера. С JDK дополнительно проверяются касания в меню, пропуск роликов, переход к управлению, геймпады, отчёт о кадрах, выбор профиля и пропорции сцены на 16 размерах экрана.

### Что изменилось в 1.3.11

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

Локальная версия работает с данными игры 1.1.3.0. Игровая логика исполняется на ARM64. Графический слой использует DXVK Native и системный Vulkan. Настройка 120 FPS задаёт целевую частоту. Время загрузки и частота кадров зависят от устройства, уровня и режима графики.

Для полной сборки нужны локальная копия игры, сгенерированные модули трансляции и диспетчеризации, таблицы ресурсов и звука, файлы совместимости Win32, зависимости SDL и DXVK Native, Android SDK и NDK, а также локальная обвязка сборки. Эти компоненты, игровые ресурсы, переведённый код игры, ключи подписи и установочный APK в публикацию не входят. Скрипты разработчика в подпапках предполагают наличие этих зависимостей.

При сообщении об ошибке укажите устройство, версию Android, настройки графики, уровень и действия для воспроизведения. Не прикладывайте архивы игры, ключи или персональные данные.

---

This repository includes the Android ARM64 port, Dimobox Engine and the Windows PC/VR mod. Recompilated 1.3.11 includes platform integration source and standalone tests for the menu, display profiles and frame diagnostics. Run `python verify.py` with Clang, optionally adding `--jdk` with your JDK path. A full game build requires the private translation workspace, local dependencies and an original game installation. Game binaries, assets and signing credentials are excluded.
