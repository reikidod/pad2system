# Сборка Pad2System

## Поддерживаемое окружение

- Windows 10/11 x64.
- Visual Studio 2022 или Build Tools с workload Desktop development with C++.
- CMake 3.24+.
- Git в PATH.
- Интернет при первом запуске FetchContent.

## Зависимости сборки

CMake загружает закреплённые версии исходников:
- SDL2 release-2.30.11 — статическая библиотека.
- Dear ImGui v1.91.8.
- ViGEmClient v1.16.18.0 — статически компилируемый SDK клиента.

ViGEmClient upstream объявлен retired. ViGEmBus — отдельный системный драйвер, необходимый для создания виртуального контроллера, но не нужен для компиляции. HidHide необязателен.

## Сборка приложения

Откройте Developer PowerShell в корне репозитория:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

Результат: build/out/Pad2System.exe. Версия берётся из корневого файла VERSION.

## Сборка Setup.exe

Установите [Inno Setup](https://jrsoftware.org/inno-setup/downloads) 6 или новее:

```powershell
$version = (Get-Content VERSION -Raw).Trim()
ISCC.exe "/DAppVersion=$version" installer/Pad2System.iss
```

Результат: build/release/Pad2System-$version-Setup.exe.

Установщик копирует приложение и README/LICENSE, создаёт ярлыки и запись удаления. Драйверы ViGEmBus и HidHide в него не входят.

## Сборка portable ZIP

```powershell
$version = (Get-Content VERSION -Raw).Trim()
$stage = "build/stage/Pad2System"
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item build/out/Pad2System.exe, portable.txt, README.md, LICENSE $stage
New-Item -ItemType Directory -Force build/release | Out-Null
Compress-Archive -Path "$stage/*" -DestinationPath "build/release/Pad2System-$version-portable.zip" -Force
Copy-Item "build/release/Pad2System-$version-portable.zip" "build/release/Pad2System-win-x64.zip" -Force
```

Второе имя — совместимый alias для текущего встроенного обновлятора, который ищет строго Pad2System-win-x64.zip. Оба архива идентичны.

## Статический анализ и тесты

CI устанавливает cppcheck и запускает:

```powershell
cppcheck --enable=warning --error-exitcode=1 --inline-suppr --suppress=missingIncludeSystem --suppress=missingInclude --std=c++17 -I src src/main.cpp src/ui_widgets.h
```

Отдельного тестового проекта и CTest suite в репозитории сейчас нет. CI не заявляет о выполнении тестов, пока они не появятся.

## GitHub Actions

- Push и Pull Request в main запускают Windows x64 build и cppcheck.
- Push тега vX.Y.Z дополнительно проверяет совпадение с VERSION, создаёт Setup.exe, portable ZIP и SHA-256, затем публикует GitHub Release.
- Push в main сам по себе релиз не создаёт.
- workflow_dispatch не публикует релизы; для публикации нужен tag push.

## Runtime-проверка

Перед распространением проверьте на Windows 10/11 x64 подключение физических контроллеров, виртуальные Xbox 360 и DualShock 4, оба слота, HidHide hide/unhide, сохранение настроек и профилей, перенос portable-папки и обновление через GitHub Releases.

Компиляция не подтверждает эти runtime-сценарии.
