# Статус порта Kord (Quest 3 -> Android) — 2026-12-28

## Что уже сделано

- [x] Оригинальный APK `Kord 0.5.5` (`com.pangames.kord`, Unity 2022.3.41f1, IL2CPP, arm64-v8a) разобран, залит в приватный release `base-apk/KORD_ORIGINAL.apk` (SHA-256 `0159fe2c…c3239`, 221 910 216 байт). Оригинал не изменялся.
- [x] Приватный репозиторий `velikiyrazrabotchik/kord-android-port` — код, скрипты, workflow, документация.
- [x] **Raw-патч APK** (apktool не работает на mipmap-ресурсах):
  - `tools/axml_patch.py` — бинарный `AndroidManifest.xml`: удалены VR-only объявления (`android.hardware.vr.headtracking`, `com.oculus.intent.category.VR`, focusaware, `vr_only`, `supportedDevices`), размер 7000 -> 6500 байт;
  - `tools/patch_apk_raw.py` — плюс `boot.config` (удалены `xrsdk-pre-init-library`, `xr-*`) и `assets/bin/Data/globalgamemanagers.assets.split*`:
    - `XRGeneralSettings` ("Android Settings"): обнулены `m_LoaderManagerInstance` и `m_InitOnStartup`;
    - `XRManagerSettings` ("Android Providers"): обнулён `m_Loaders.count`.
  - Все остальные записи APK копируются как есть.
- [x] GitHub Actions `.github/workflows/build.yml`: raw-патч -> zipalign -> apksigner (debug keystore) -> aapt2-проверки -> artifact `kord-flat-apk`; job `emulator` (API 30 x86_64 google_apis, ARM-трансляция `libndk_translation.so`) — install/launch/logcat/screencap, artifact `kord-emulator-diagnostics`.
- [x] **Прорыв (run 52308867227):** APK с отключённым XR-инитом больше **не падает** в `libOculusXRPlugin.so (OculusSystem::OculusSystem)` — приложение живёт, грузит `OVRPlugin` (`JNI_OnLoad`), проходит `XRGeneralSettings.Awake`, начинает загрузку сцены `level0` (GorillaPlayer, сцена уровня). Черный экран на скриншоте на ~80-й секунде — сцена ещё грузилась под ARM-трансляцией (лог: `Referenced script (GorillaLocomotion.DesktopTestControls) on this Behaviour is missing!` в 13:56:55, скриншот в 13:57:06).
- [x] Артефакты последнего успешного прогона: APK `kord-flat-apk` id `18056575793` (219 724 034 байт zip; внутри APK 221 MB), диагностика `kord-emulator-diagnostics` id `18055172988`; локально `kord-port/work/diag2/` (logcat, screen.png, start.txt).
- [x] `build.yml` обновлён: emulator-скрипт теперь опрашивает приложение до 5 минут (15 x 20 c), снимает `screen_1..15.png`, пишет `poll.txt` (размер скриншотов, pid, хвост Unity-логов), останавливается при получении контента на 3 опроса подряд. Запущен run `52310148028` (dispatch, run_emulator=true): build успешен, emulator job был in_progress на момент ухода.
- [x] Анализ сцены `level0` (209 объектов: 61 GameObject, 28 MonoBehaviour):
  - `GorillaPlayer`: `DesktopTestControls` (отсутствует в билде), `HandStepSounds`, `GorillaLocomotion.Player`, `Unity.XR.CoreUtils.XROrigin`;
  - `LeftHand Controller`, `RightHand Controller`: `UnityEngine.InputSystem.XR.TrackedPoseDriver` (позы XRController);
  - `Main Camera`: `TrackedPoseDriver` (`<XRHMD>/centerEyePosition/Rotation`, trackingState) + `ColorGrade`;
  - сеть `Svyaz` / Normal.Realtime (`RealtimeView`, `Realtime`, `AutoReconnect`, `RealtimeAvatarManager`), геймплей (`TagGame`, `KeyPortal`, `KeySpawn`, `SceneTeleporter`, `Feast`, `TagGoal`, `DeathZone`, `Lurker`, `LurkerSpawner`, `VRPhysicsRig.GrassField`), UI Canvas (`GraphicRaycaster`, `CanvasScaler`, `Text`), EventSystem + StandaloneInputModule.
  - `UnityEngine.InputSystem` (Input System 1.7.0) в сборке есть; activeInputHandler=2 (Both).
  - **`DesktopTestControls` отсутствует в `global-metadata.dat` (0 вхождений)** — класс вырезан/editor-only в Android-билде. Готового desktop-режима в APK нет.
- [x] Анализ метаданных: заголовок `global-metadata.dat` нестандартный (XOR `(i+6)&0xFF` на первых ~0x168 байтах даёт правдоподобные значения, но стандартная раскладка Il2CppDumper v29/31 не сходится); строки типов/литералов частично plaintext. Il2CppDumper пока не работает.

## Ближайшие шаги (продолжение)

1. Проверить run `52310148028` (или свежий dispatch workflow `build.yml` с `run_emulator=true`). Скачать свежий `kord-emulator-diagnostics` (брать самый новый по `created_at`/id) и `kord-flat-apk` через GitHub API. Посмотреть `poll.txt`, `screen_1..N.png`, `logcat.txt`:
   - появился ли рендер сцены (не чёрный экран), какие ещё warning/exception от Unity;
   - если чёрный экран/зависание — смотреть последние строки Unity-лога и native crash (debuggerd), при необходимости ещё увеличить время ожидания и добавить `dumpsys meminfo`/`top`.
2. Реализовать flat-управление для телефона. Так как `DesktopTestControls` вырезан, варианты:
   - **DEX-оверлей в APK** (собирать javac+d8 в GitHub Actions, добавить `classes2.dex`, подменить activity в манифесте на свой подкласс `UnityPlayerActivity`): экранный джойстик/кнопки, инъекция touch/key событий в Unity (legacy `Input`/Input System);
   - если `GorillaLocomotion.Player`/`JoyTurn` читают XR-устройства (`UnityEngine.XR.InputDevices` или InputSystem XRController) — нужен мост, эмулирующий XR-ввод (сложнее; смотреть строки/методы Player в `libil2cpp.so`/metadata, либо патчить нативный код);
   - для ориентации камеры без XR: TrackedPoseDriver на Main Camera не найдёт XRHMD-устройство; камера, вероятно, останется на месте — проверить по скриншоту; при необходимости добавить собственный источник вращения камеры (инъекция мыши/акселерометра или патч).
3. Проверить запуск на реальном arm64-устройстве (эмулятор x86_64 работает только через ARM-трансляцию и очень медленный).
4. Обновить `docs/STATUS.md`, `docs/TECHNICAL_NOTES.md`, README; выложить APK-артефакт/ссылку.

## Ограничения / блокеры

- Нет локального JDK/Android SDK/Gradle/.NET — сборка и тесты только через GitHub Actions (приватный репо, `workflow_dispatch`).
- Нет физического Android-устройства; эмулятор медленный (ARM-трансляция).
- `global-metadata.dat` обфусцирован (OPS.Obfuscator), Il2CppDumper не работает; `DesktopTestControls` в билде отсутствует.
- `XRManagerSettings` после патча даёт безвредный warning о layout (`Read 68 bytes but expected 80 bytes`), т.к. обнулён count массива loaders; XR-инит отключён.

## Полезные пути и команды

- Локальная копия репо: `kord-port\repo\` (обновлять и пушить через GitHub API, PAT не хранить в файлах).
- Work APK/диагностика: `kord-port\out\Kord-Flat-debug.apk`, `kord-port\work\diag2\`.
- Анализ сцены: `kord-port\work\analyze_scene.py` (env `MERGED=…\kord-port\work\merged_data`, вывести в UTF-8 файл).
- Portable Python: `C:\Users\Школьник\AppData\Local\Temp\opencode\pytools\py\python.exe` (androguard, UnityPy, lief, capstone).
- Il2CppDumper + .NET 7: `C:\Users\Public\kordtools\`.
- GitHub API: `Authorization: Bearer $env:GITHUB_TOKEN`, `User-Agent: opencode`, `Accept: application/vnd.github+json`; artifact zip: `GET /repos/velikiyrazrabotchik/kord-android-port/actions/artifacts/<id>/zip` (обязательно с Accept-заголовком).
- Dispatch: `POST /repos/velikiyrazrabotchik/kord-android-port/actions/workflows/build.yml/dispatches` с `{"ref":"main","inputs":{"run_emulator":"true","keep_xr":"false"}}`.
- Оригинальный APK: `C:\Users\Школьник\Documents\КОГДАЗВОНЯТКОЛОКОЛА.apk` (не изменять).
