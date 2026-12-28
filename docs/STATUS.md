# Текущий статус и план продолжения

Обновлено: 2026-12-28 (сессия на ноутбуке пользователя).

## Что уже сделано

- [x] Найден исходник: `C:\Users\Школьник\Documents\КОГДАЗВОНЯТКОЛОКОЛА.apk` (221 910 216 байт).
- [x] APK распакован в `kord-port/work/apk` (≈520 МБ). Оригинал не изменялся.
- [x] Разобран `AndroidManifest.xml` через androguard: пакет `com.pangames.kord`, `Kord 0.5.5` (versionCode 6), minSdk 29, targetSdk 34, Unity 2022.3.41f1, только `arm64-v8a`, Vulkan.
- [x] Найдены VR-ограничения в манифесте:
  - `uses-feature android.hardware.vr.headtracking required=true version=1` — не даст установить на обычный телефон;
  - activity category `com.oculus.intent.category.VR`;
  - metadata `com.oculus.vr.focusaware=true`, `com.samsung.android.vr.application.mode=vr_only`, `com.oculus.supportedDevices=quest2|cambria|eureka`.
- [x] `boot.config`: `xrsdk-pre-init-library=OculusXRPlugin` и XR-флаги; нужно отключать для плоского режима.
- [x] Собрана Portable Python-среда (`androguard`, `UnityPy`, `lief`, `capstone`).
- [x] Split-файлы Unity (`*.splitN`) склеены в `kord-port/work/merged_data`; UnityPy читает сцены (`level0`…`level9`) и `globalgamemanagers`.
- [x] Из `globalgamemanagers` извлечены список сцен и `PlayerSettings`:
  - 10 сцен: `main scene`, `FUcked scene`, `monument`, `kids party`, `lair`, `tiling`, `book`, `courtyard`, `household`, `Heaven`;
  - `activeInputHandler=2` (New Input System + старый? в Unity 2 = Both);
  - `ProductName=Kord`, `CompanyName=PanGames`.
- [x] Установлены Portable .NET 7 runtime + Il2CppDumper 6.7.46 в `C:\Users\Public\kordtools`.
- [x] **Важная находка:** в metadata есть класс `GorillaLocomotion.DesktopTestControls` — в игре, вероятно, уже есть flat/desktop-режим или тестовое управление с клавиатуры. Также есть `TagGame`, `Player`, `VRPhysicsRig`, `PlayerList`, `ModPanel` и др.
- [x] Сделан и запушен в `velikiyrazrabotchik/fake-openxr-kord` минимальный stub `libopenxr_loader.so` (CMake + GitHub Actions, артефакт собран успешно) — запасной вариант, если понадобится подменить OpenXR loader.
- [x] Создан этот приватный репозиторий `velikiyrazrabotchik/kord-android-port` и сохранён прогресс.
- [x] Оригинальный APK загружен в приватный release `base-apk` (`KORD_ORIGINAL.apk`, SHA-256 `0159fe2c...c3239`), чтобы GitHub Actions могли его скачивать.
- [x] Добавлены `tools/patch_decoded.py` и workflow `.github/workflows/build.yml`.
- [x] apktool 2.9.3 не смог пересобрать APK (падает на mipmap-ресурсах, run 52306491798). Решение: **raw-патч APK без apktool** — `tools/axml_patch.py` (правка бинарного `AndroidManifest.xml`: удалены `vr.headtracking`, category `com.oculus.intent.category.VR`, meta-data `focusaware`, `vr_only`, `supportedDevices`) + `tools/patch_apk_raw.py` (замена `AndroidManifest.xml` и `assets/bin/Data/boot.config` с удалением XR-ключей, остальные записи копируются как есть). Локально скрипт отработал: `Kord-Flat-unsigned.apk` = 221 909 908 байт (манифест 7000→6500 байт).
- [x] Workflow `.github/workflows/build.yml` переписан на raw-патч: python-патч → zipalign → apksigner (debug keystore) → `aapt2 dump badging/xmltree` → artifact `kord-flat-apk`; job `emulator` (API 30 x86_64 google_apis) для smoke-теста установки/запуска.

## Текущая блокировка / ключевая проблема

`global-metadata.dat` не имеет стандартной сигнатуры `AF 1B B1 FA`:

```
0000: 7e 07 08 09 42 50 65 0d 82 20 10 11 32 68 14 15
0010: fa 7d 6b 19 ae 9c 00 1d ee 61 a1 21 3a 29 24 25
```

Il2CppDumper пишет `ERROR: Metadata file not found or encrypted.` Похоже на обфускацию/шифрование заголовка метаданных (в сборке есть `OPS.Obfuscator.dll`), при этом строки в файле читаются как обычный текст. Варианты:
1. Найти в `libil2cpp.so` код расшифровки заголовка (xref на чтение `global-metadata.dat` / magic) и восстановить/расшифровать header, затем запустить Il2CppDumper.
2. Запустить игру на эмуляторе/устройстве и снять расшифрованный `global-metadata.dat` из памяти (frida / gdb / /proc/pid/mem).
3. Патчить без дампа: напрямую в нативной библиотеке или через анализ metadata (строки/оффсеты методов).
4. Проверить, не является ли это известным форматом OPS.Obfuscator (погуглить/посмотреть сигнатуры в `libil2cpp.so`).

## Следующие шаги (в порядке приоритета)

1. **Ответить на вопрос по `DesktopTestControls`** — найти его поведение:
   - попробовать расшифровать metadata / получить dump.cs;
   - параллельно искать в строках `libil2cpp.so` и `global-metadata.dat` ключи вроде `DesktopTestControls`, `WASD`, `KeyCode`, `SetActive`, `enabled`.
2. **Сделать минимальный патч APK для плоского запуска** (можно проверить на эмуляторе в GitHub Actions):
   - `AndroidManifest.xml`: убрать/ослабить `android.hardware.vr.headtracking`, убрать category `com.oculus.intent.category.VR`, `vr_only`, при желании `focusaware`.
   - `assets/bin/Data/boot.config`: убрать `xrsdk-pre-init-library=OculusXRPlugin`, `xr-*`, `xrsdk-*`; проверить, не требуется ли `libopenxr_loader.so` / OVR-заглушки.
   - Пересобрать/подписать APK (apksigner) — удобнее через GitHub Actions workflow.
3. **Добавить управление для телефона**:
   - если `DesktopTestControls` работает с клавиатуры — транслировать касания/экранный геймпад в клавиатурные события (Java/нативная прослойка или виртуальный ввод);
   - если управление идёт через XR Input System — подменить/эмулировать XR-устройства или инжектить touch-ввод в `InputSystem` (можно через `libil2cpp.so` патч или Unity Input System runtime).
4. **Проверка**: установить APK на реальный Android arm64 (через `adb`) или поднять Android-эмулятор в GitHub Actions (учесть, что APK только arm64; искать образ с ARM translation / arm64 runner).
5. **Если патч не выйдет** — fallback: собрать заново плоскую игру на Unity/Godot с извлечёнными ассетами (UnityPy уже читает сцены и ресурсы), начиная с главного меню/первой сцены.

## Как продолжить дома

```powershell
# 1. Клонировать репозиторий
git clone https://github.com/velikiyrazrabotchik/kord-android-port.git
cd kord-android-port

# 2. Положить оригинальный APK в корень как KORD_ORIGINAL.apk
#    (файл НЕ хранится в репозитории; SHA-256 см. docs/TECHNICAL_NOTES.md)

# 3. Установить Python-зависимости из tools/requirements.txt
pip install -r tools/requirements.txt

# 4. Запустить скрипты анализа из tools/
```

Для сборки APK без локального Android SDK используйте GitHub Actions workflow в `.github/workflows/`.
