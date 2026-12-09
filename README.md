# Pad2System

[English](README.en.md) · **Русский**

![Pad2System — universal gamepad mapping for Windows](docs/images/project-banner.svg)

<p align="center"><strong>Универсальный контроллер для Windows</strong><br>Преобразуйте совместимый геймпад в виртуальный Xbox 360 или DualShock 4.</p>

<p align="center"><a href="https://github.com/reikidod/pad2system/releases/latest">Последний релиз</a> · <a href="https://github.com/reikidod/pad2system/issues">Поддержка</a> · <a href="LICENSE">MIT License</a></p>

**Pad2System** — эмулятор геймпада для Windows: принимает ввод совместимых контроллеров, включая Sony DualSense (PS5), и преобразует его в виртуальный Xbox 360 или DualShock 4.

[![Latest release](https://img.shields.io/github/v/release/reikidod/pad2system?display_name=tag)](https://github.com/reikidod/pad2system/releases/latest)
[![MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![Windows x64](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D6)
[![CI](https://github.com/reikidod/pad2system/actions/workflows/windows-build.yml/badge.svg)](https://github.com/reikidod/pad2system/actions/workflows/windows-build.yml)
[![Downloads](https://img.shields.io/github/downloads/reikidod/pad2system/total)](https://github.com/reikidod/pad2system/releases)
[![Stars](https://img.shields.io/github/stars/reikidod/pad2system)](https://github.com/reikidod/pad2system/stargazers)

## Что это и зачем

Pad2System — небольшое Windows-приложение для создания виртуального игрового контроллера из совместимого физического геймпада. Оно позволяет выбрать режим Xbox 360 или DualShock 4 и настроить передачу кнопок, стиков и триггеров. Приложение рассчитано на игры и Steam, которым удобнее работать с виртуальным контроллером. Для создания виртуального устройства требуется отдельный системный драйвер ViGEmBus.

## Возможности

Подтверждены текущим исходным кодом:

- Виртуальные устройства Xbox 360 и DualShock 4 через ViGEmBus.
- Поддержка физических DualShock 4 и DualSense по USB и Bluetooth через SDL2 HIDAPI (при доступности устройства в Windows).
- Чтение кнопок DualSense, стиков, адаптивных триггеров как обычных аналоговых осей, тачпада и состояния батареи в пределах возможностей SDL2.
- До двух контроллеров с независимым запуском и повторным подключением слотов.
- Переназначение физических кнопок на виртуальные.
- Настройка мёртвых зон, инверсии осей и обмена стиков.
- Световая панель совместимых DualShock 4 / DualSense: выключение, один цвет, радуга, уровень заряда, цвет от игры/Steam.
- Тачпад совместимых устройств: управление курсором, тап-клик, прокрутка двумя пальцами.
- Профили: сохранение, загрузка и удаление настроек режима, стиков, переназначения, света и тачпада.
- Глобальные горячие клавиши для паузы и запуска/остановки эмуляции.
- Состояние контроллера и батареи, журнал событий с копированием.
- Необязательное скрытие физического контроллера через HidHide.
- Проверка обновлений GitHub Releases и обновление EXE без замены пользовательских настроек.

> Настройка «Отображение геймпада» управляет только визуализацией внутри окна Pad2System. Отдельный системный overlay поверх игр в текущем коде не реализован.

## Скриншоты

<p align="center">
  <img src="docs/images/screenshots-overview.webp" alt="Pad2System: страница геймпада, настройки управления и системные компоненты" width="100%">
</p>

На снимках показаны три реальные страницы приложения: главное окно геймпада, настройки управления с частотой опроса и состояние ViGEmBus/HidHide.

## Установка

### Требования

- Windows 10 или Windows 11, x64.
- Для сборки: Visual Studio 2022 / Build Tools с workload Desktop development with C++, CMake 3.24+ и Git.
- ViGEmBus обязателен для виртуального контроллера; HidHide необязателен и скрывает физическое устройство от Steam и игр.

Официальные источники:
- [ViGEmBus releases](https://github.com/nefarius/ViGEmBus/releases) — upstream-репозиторий архивирован, проект больше не развивается.
- [HidHide releases](https://github.com/nefarius/HidHide/releases).
- [Visual Studio 2022 / Build Tools](https://visualstudio.microsoft.com/vs/older-downloads/).
- [CMake](https://cmake.org/download/).
- [Git for Windows](https://git-scm.com/download/win).

Pad2System Setup не устанавливает драйверы. Их установка выполняется отдельно с подтверждением Windows.

### Установщик

Начиная с v0.1.45, каждый опубликованный релиз содержит установщик `Pad2System-X.Y.Z-Setup.exe` и portable ZIP.

1. Откройте [Releases](https://github.com/reikidod/pad2system/releases).
2. Скачайте Setup.exe, запустите и выберите папку установки.
3. Запустите Pad2System из меню «Пуск» или с рабочего стола.
4. Установите ViGEmBus, если он ещё не установлен.


### Portable ZIP

1. Скачайте `Pad2System-X.Y.Z-portable.zip` со страницы Releases и распакуйте в постоянную папку.
2. Оставьте `portable.txt` рядом с `Pad2System.exe`.
3. Запустите EXE. Настройки и профили будут храниться рядом с приложением.

Файл `Pad2System-win-x64.zip` — совместимый архив для встроенного обновлятора. Он идентичен версионному portable ZIP. При обновлении через приложение скачивать архив вручную не требуется.

## Быстрый старт

1. Установите ViGEmBus; перезагрузитесь, если этого потребует драйвер.
2. Установите приложение или распакуйте portable ZIP.
3. Подключите совместимый геймпад по USB или Bluetooth. DualSense определяется через встроенный HIDAPI-драйвер SDL2.
4. Выберите Xbox 360 или DualShock 4.
5. Нажмите «Запустить эмуляцию».
6. Проверьте виртуальный контроллер в настройках Steam.

Если Steam видит два устройства, настройте HidHide: добавьте Pad2System в allow-list и включите скрытие физического геймпада.

## Использование

- **Профили:** сохраняйте, загружайте и удаляйте конфигурации на странице «Профили».
- **Переназначение:** выберите виртуальную кнопку для каждой физической кнопки.
- **Стики:** настройте мёртвые зоны, инверсию и обмен осей.
- **Световая панель и тачпад:** доступны только на устройствах, предоставляющих соответствующие возможности.
- **Горячие клавиши:** глобальные сочетания настраиваются в «Управление». По умолчанию Ctrl+Alt+F10 — пауза/возобновление, Ctrl+Alt+F11 — запуск/остановка.
- **Журнал:** откройте «Журнал» и нажмите «Копировать» для добавления диагностики в Issue.

При наличии `portable.txt` данные хранятся рядом с EXE (`settings.ini`, `profiles/`). Иначе приложение использует `%APPDATA%\pad2steam`.

## Частые проблемы

**Геймпад не определяется.** Проверьте USB/Bluetooth и состояние устройства в Windows, закройте другие программы управления геймпадом, нажмите «Обновить список».

**Не найден ViGEmBus.** Проверьте компонент на странице «Система» и установите драйвер из [официальных релизов](https://github.com/nefarius/ViGEmBus/releases). Репозиторий upstream архивирован и больше не поддерживается.

**Steam видит два геймпада.** Установите [HidHide](https://github.com/nefarius/HidHide/releases), добавьте Pad2System в список разрешённых приложений и включите скрытие физического устройства.

**Не работает световая панель или тачпад.** Не все контроллеры предоставляют эти функции. Закройте другие программы управления и проверьте доступность возможностей на соответствующей странице.

**Антивирус предупреждает об EXE.** Не отключайте защиту. Скачивайте файлы только из официального Releases, сверяйте SHA-256 и отправляйте подозрительный файл на проверку производителю антивируса.

**Как сообщить об ошибке.** Создайте [Bug Report](https://github.com/reikidod/pad2system/issues/new?template=bug_report.yml), укажите версии приложения и Windows, модель геймпада, режим, шаги, ожидаемое и фактическое поведение. Скопируйте журнал из страницы «Журнал». Удалите личные данные.

## Сборка из исходников

Окружение: Windows 10/11 x64, Visual Studio 2022 с Desktop development with C++, CMake 3.24+ и Git. Интернет нужен при первой конфигурации CMake FetchContent.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

EXE: build/out/Pad2System.exe. Версия берётся из файла VERSION.

Сборка Setup.exe (Inno Setup 6+):

```powershell
$version = (Get-Content VERSION -Raw).Trim()
ISCC.exe "/DAppVersion=$version" installer/Pad2System.iss
```

Сборка portable ZIP:

```powershell
$version = (Get-Content VERSION -Raw).Trim()
$stage = "build/stage/Pad2System"
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item build/out/Pad2System.exe, portable.txt, README.md, LICENSE $stage
Compress-Archive -Path "$stage/*" -DestinationPath "build/release/Pad2System-$version-portable.zip" -Force
```

Release workflow дополнительно создаёт Pad2System-win-x64.zip для совместимости со встроенным обновлятором, который ищет именно это имя. CI запускает cppcheck. Отдельного тестового проекта и набора автоматических тестов сейчас нет; физические контроллеры и драйверы требуют ручной проверки на Windows.

Подробности: [docs/BUILDING.md](docs/BUILDING.md).

## Структура проекта

```text
.
├── .github/ (workflows, issue templates, PR template)
├── docs/ (building, repository setup, images)
├── installer/ (Inno Setup)
├── src/ (C++ application, UI, updater, version resource)
├── tools/ (Windows icon generator)
├── CMakeLists.txt
├── VERSION
├── CHANGELOG.md
├── LICENSE
└── README.md
```

## Участие в разработке

Перед крупными изменениями откройте Issue. Правила сборки, стиля и Pull Request описаны в [CONTRIBUTING.md](CONTRIBUTING.md).

## Лицензия

Проект распространяется по [MIT](LICENSE). Лицензии сторонних компонентов остаются за их авторами. ViGEmBus — отдельный системный драйвер со своими условиями лицензирования и распространения.

## Благодарности

[SDL](https://github.com/libsdl-org/SDL) · [Dear ImGui](https://github.com/ocornut/imgui) · [ViGEmClient](https://github.com/nefarius/ViGEmClient) · [ViGEmBus](https://github.com/nefarius/ViGEmBus) · [HidHide](https://github.com/nefarius/HidHide)

---

[Сообщить об ошибке](https://github.com/reikidod/pad2system/issues/new?template=bug_report.yml) · [Предложить улучшение](https://github.com/reikidod/pad2system/issues/new?template=feature_request.yml) · [Releases](https://github.com/reikidod/pad2system/releases)
