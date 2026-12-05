# Настройки репозитория GitHub

Команды выполняются из локального клона с установленным и авторизованным GitHub CLI.

## Description

Текст (менее 120 символов):

> Универсальный эмулятор геймпада для Windows: виртуальные Xbox 360 и DualShock 4.

```powershell
gh repo edit reikidod/pad2system --description "Универсальный эмулятор геймпада для Windows: виртуальные Xbox 360 и DualShock 4."
```

## Topics

Предлагаемые topics (15): gamepad, controller, gamepad-emulator, emulator, xbox360, dualshock4, vigem, hidhide, steam, windows, windows-10, windows-11, cpp, imgui, sdl2.

```powershell
gh repo edit reikidod/pad2system --add-topic gamepad --add-topic controller --add-topic gamepad-emulator --add-topic emulator --add-topic xbox360 --add-topic dualshock4 --add-topic vigem --add-topic hidhide --add-topic steam --add-topic windows --add-topic windows-10 --add-topic windows-11 --add-topic cpp --add-topic imgui --add-topic sdl2
```

## Discussions

```powershell
gh repo edit reikidod/pad2system --enable-discussions
```

## Защита ветки main

В workflow job называется build. После первого успешного запуска проверьте точное имя required check в Settings → Branches. Если GitHub показывает другое имя, замените build в docs/branch-protection.json.

```powershell
gh api --method PUT repos/reikidod/pad2system/branches/main/protection --input docs/branch-protection.json
```

Правило требует Pull Request и успешный CI check, запрещает force-push и удаление ветки. Одобрений требуется 0, чтобы не блокировать одиночного сопровождающего. Для командной разработки увеличьте число до 1 или более. Нужны права администратора.

## Latest release

Новый релиз помечается latest автоматически. Проверить и при необходимости назначить последний стабильный релиз:

```powershell
$releaseId = gh api repos/reikidod/pad2system/releases/latest --jq .id
gh api --method PATCH repos/reikidod/pad2system/releases/$releaseId -F make_latest=true
```

## Private vulnerability reporting\n\nPrivate vulnerability reporting is not confirmed as enabled. Check **Settings → Security → Code security and analysis → Private vulnerability reporting** and enable it if desired. Until enabled, SECURITY.md instructs reporters to contact the maintainer privately through GitHub.\n\n## Social Preview

SVG-заготовка находится в docs/images/social-preview.svg. Размер холста — 1280×640. Она содержит название, условный символ геймпада и краткое описание, без макета интерфейса. В репозитории нет отдельного файла иконки приложения, поэтому используется нейтральный векторный символ, а не выдуманная иконка приложения.

GitHub принимает растровый Social Preview. Откройте SVG в браузере или графическом редакторе и экспортируйте PNG 1280×640. Затем откройте Settings → General → Social preview → Edit, загрузите PNG и сохраните.

## Текущее состояние на момент аудита

- Description: пустое.
- Topics: отсутствуют.
- Discussions: выключены.
- Branch protection для main: выключена.
- Latest stable release: v0.1.47 (проверено 2026-12-05).
- Social Preview: состояние настройки не подтверждено через доступные данные API; проверьте вручную в Settings → General → Social preview.
