# Технические заметки по APK Kord

## Хеши и размеры

| Объект | Размер | SHA-256 |
|---|---:|---|
| Исходный APK | 221 910 216 | `0159fe2c6e6366ad32ab365fb48c418746c1b3683bb888d4280c02e3dffc3239` (GitHub release asset `base-apk/KORD_ORIGINAL.apk`, id 958687380) |
| `classes.dex` и `classes.dex.bak` (идентичны) | 134 224 | `59890fbc04f0d73692272ef5b3711f8f6a8ad1d0f18c2b2424c33ed1f99f74a5` |
| `lib/arm64-v8a/libopenxr_loader.so` | 431 224 | `4c8e221610dc4f8499ca6588d0d33f95d64a2edf8d6f17a5ac21fbd1fb58745d` |
| `lib/arm64-v8a/libOculusXRPlugin.so` | 2 749 432 | `28f370e0babe50eb344a52a9842b60f457524d711a350b8e2e51674e60b0c8ba` |
| `lib/arm64-v8a/libOVRPlugin.so` | 3 702 472 | `25c258d5b34ccb966d86a4e6dab60e61a456c1131319690a8f4e4ea637d49e70` |
| `lib/arm64-v8a/libmain.so` | 6 728 | `99ff37255bf2a62d258dd1143ce8c8b6ce9781f5966e777e177bd4dde5a19eed` |
| `lib/arm64-v8a/libil2cpp.so` | 53 018 240 | (посчитать) |
| `assets/bin/Data/Managed/Metadata/global-metadata.dat` | 9 502 512 | (посчитать) |

## Манифест (androguard)

```
package com.pangames.kord
versionName 0.5.5, versionCode 6
minSdk 29, targetSdk 34, compileSdk 34
permissions: INTERNET, RECORD_AUDIO, MODIFY_AUDIO_SETTINGS
uses-feature:
  android.hardware.vulkan.version required=true
  android.hardware.microphone required=false
  android.hardware.touchscreen required=false
  android.hardware.touchscreen.multitouch required=false
  android.hardware.touchscreen.multitouch.distinct required=false
  android.hardware.vr.headtracking required=true version=1   <-- блокер установки на телефон
application: allowBackup=false, extractNativeLibs=true
activity: com.unity3d.player.UnityPlayerActivity, exported=true, launchMode=2,
          screenOrientation=0, hardwareAccelerated=false, resizeableActivity=false
  intent-filter: MAIN + LAUNCHER + category com.oculus.intent.category.VR
  meta-data:
    unityplayer.UnityActivity=true
    notch_support=true
    com.oculus.vr.focusaware=true
    com.samsung.android.vr.application.mode=vr_only
    com.unity.xr.oculus.LowOverheadMode=false
    com.unity.xr.oculus.LateLatching=false
    com.unity.xr.oculus.LateLatchingDebug=false
    com.oculus.supportedDevices=quest2|cambria|eureka
```

## `boot.config`

```
wait-for-native-debugger=0
hdr-display-enabled=0
gc-max-time-slice=3
xrsdk-pre-init-library=OculusXRPlugin
xr-usable-core-mask-enabled=1
xr-vulkan-extension-fragment-density-map-enabled=1
xr-low-latency-audio-enabled=1
xr-require-backbuffer-textures=0
xr-keyboard-overlay-enabled=1
xr-pipeline-cache-enabled=1
xr-skip-B10G11R11-special-casing=1
xr-hide-memoryless-render-texture=1
xr-skip-audio-buffer-size-check=1
xr-meta-enabled=1
androidStartInFullscreen=1
androidRenderOutsideSafeArea=1
build-guid=6bd4de8efcc74c3eba012899c574717e
```

## Unity build

- Unity `2022.3.41f1`, IL2CPP, arm64-v8a, Vulkan (`m_GraphicsAPIs=[21]`).
- `activeInputHandler=2`.
- Scenes (`BuildSettings`):
  0. `Assets/Scenes/main scene.unity`
  1. `Assets/Scenes/FUcked scene.unity`
  2. `Assets/Scenes/monument.unity`
  3. `Assets/Scenes/kids party.unity`
  4. `Assets/Scenes/lair.unity`
  5. `Assets/Scenes/tiling.unity`
  6. `Assets/Scenes/book.unity`
  7. `Assets/Scenes/courtyard.unity`
  8. `Assets/Scenes/household.unity`
  9. `Assets/Scenes/Heaven.unity`
- Подключённые сборки (выборка): `Assembly-CSharp.dll`, `Unity.XR.Oculus.dll`, `Unity.XR.OpenXR.dll`, `Unity.XR.Management.dll`, `Unity.InputSystem.dll`, `Oculus.Platform.dll`, `Normal.Realtime.dll` (переименован в `Svyaz`), `LiteNetLib.dll`, `OPS.Obfuscator.dll`, `OPS.Serialization.Json.dll`, `Newtonsoft.Json.dll`.
- `RuntimeInitializeOnLoads.json`:
  - `ColorGrade.Clear`, `QuestRuntimeSettings.Apply`, `Svyaz.Realtime.Hook`
  - `GorillaLocomotion.Book.Clear`, `DeathZone.Hook`, `GroupTravel.Hook`, `SceneTeleporter.Hook`, `Afk.Hook`, `Banned.Boot`, `Haunt.Clear`, `Kicked.Boot`, `MimicNoTag.Boot`, `ModPanel.Clear/Make`, `NeverAlone.Hook`, `PlayerList.Clear/Make`, `PlayerName.Clear`, `PrivateCode.Clear`, `VersionCheck.Boot`, `MetaLicense.Boot`
  - `Unity.XR.Management.XRGeneralSettings.AttemptInitializeXRSDKOnLoad` и `AttemptStartXRSDKOnBeforeSplashScreen`
  - `Unity.XR.Oculus.OculusLoader.RuntimeLoadOVRPlugin`
  - `Normal.Realtime` / `Debugger` init.

## Сцены и скрипты

`level0` (главная сцена) содержит 209 объектов, среди них:
`GorillaPlayer`, `Gorilla Rig`, `Main Camera`, `LeftHand Controller`, `RightHand Controller`, `LeftHand Follower`, `RightHand Follower`, `Camera Offset`, `Realtime`, `Environment`, `Canvas`, `EventSystem`, `Key Portal`, `HANGMAN`, `LurkSPawner`, `Feast`, `keyspawner`, `teleporter goal`, `eath treigger`, `Grass Field` и др.

MonoBehaviour в `level0` (pathID → класс):
- 182 `UnityEngine.EventSystems.EventSystem`
- 183 `Svyaz.Realtime` (Realtime)
- 184 `GorillaLocomotion.DesktopTestControls` ← **ключевой класс для flat-режима**
- 185 `GorillaLocomotion.TagGame`
- 186/199 `Svyaz.RealtimeView`
- 187 `UnityEngine.UI.Text`
- 188 `UnityEngine.UI.GraphicRaycaster`
- 189 `UnityEngine.UI.CanvasScaler`
- 190 `GorillaLocomotion.KeyPortal`
- 191 `UnityEngine.EventSystems.StandaloneInputModule`
- 192 `Lurker`
- 193 `GorillaLocomotion.SceneTeleporter`
- 194 `GorillaLocomotion.HandStepSounds`
- 195 `Svyaz.AutoReconnect`
- 196 `Svyaz.RealtimeAvatarManager`
- 197 `LurkerSpawner`
- 198 `GorillaLocomotion.Feast`
- 200 `GorillaLocomotion.KeySpawn`
- 201 `GorillaLocomotion.TagGoal`
- 202 `VRPhysicsRig.GrassField`
- 203 `GorillaLocomotion.DeathZone`
- 204 `GorillaLocomotion.Player`
- 205 `Unity.XR.CoreUtils.XROrigin`
- 206/207 `UnityEngine.InputSystem.XR.TrackedPoseDriver` (RightHand/LeftHand Controller)
- 208 `UnityEngine.InputSystem.XR.TrackedPoseDriver` (Main Camera)
- 209 `ColorGrade`

`globalgamemanagers.assets`: 1780 `MonoScript` (все скрипты игры).

## Обфускация metadata

Первые байты `global-metadata.dat`:

```
7e 07 08 09 42 50 65 0d 82 20 10 11 32 68 14 15
fa 7d 6b 19 ae 9c 00 1d ee 61 a1 21 3a 29 24 25
```

Стандартной сигнатуры `AF 1B B1 FA` нет во всём файле. При этом строки (`Assembly-CSharp` на смещении 8 542 603, `mscorlib` на 5 036 051) читаются как обычный текст. Вероятно, зашифрован/изменён только заголовок или применяется потоковое шифрование по блокам (OPS.Obfuscator).

## Полезные строки из metadata (кастомные подсказки/тултипы)

- `kord_banned_until`, `kord_color`, `kord_mic`, `kord_mod_name`, `kord_player_id`, `kord_unlock_`, `kord_unlocks`, `modhide|&kord_mod_undercover`
- `svyaz.server`, `https://gist.githubusercontent.com/Pan000020/0281a255797fb656ffda4433ef41b68f/raw/server2.txt`
- `hand this close (meter) + grip = grab`, `hand this close to button collider (meter) = press. inside = always`
- `move from hand, meter, in book space ...`, `press = same ray`
- `DesktopTestControls` в списке классов, но его строки/тултипы ещё не извлечены.

## Скрипты

- `tools/merge_unity_splits.py` — склеивает `*.splitN` из распакованного APK в читаемые файлы для UnityPy.
- `tools/inspect_apk.py` — выводит манифест, файлы, права через androguard.
- `tools/inspect_unity.py` — читает `globalgamemanagers` (сцены, настройки) и сцены через UnityPy.
- `tools/scan_metadata_strings.py` — быстрый поиск ключевых строк в `global-metadata.dat`.
- `tools/hash_apk.ps1` — SHA-256 исходного APK.

## Внешние ссылки/инструменты

- Il2CppDumper: https://github.com/Perfare/Il2CppDumper/releases/tag/v6.7.46
- UnityPy: https://github.com/K0lb3/UnityPy
- androguard: https://github.com/androguard/androguard
- apktool / apksigner / Android build-tools — понадобятся для пересборки и подписи APK.


## Обновление 2026-12-28 (вечер): flat-запуск без краша

### Что изменено в APK (tools/patch_apk_raw.py)

Кроме `AndroidManifest.xml` и `boot.config`, патчится `assets/bin/Data/globalgamemanagers.assets` (склеенный из `.split0` + `.split1`, 1 556 264 байт; в APK размер файлов не меняется, патч идет в `.split1`):

- `XRGeneralSettings` («Android Settings»), MonoScript 1458, объект на 0x17bee8 (в склеенном файле), payload 0x17bf18:
  - `+0x00..+0x0b` PPtr `m_LoaderManagerInstance` (fileID=0, pathID=1800) -> нули;
  - `+0x0c` `m_InitOnStartup` (1) -> 0 (4 байта с паддингом).
- `XRManagerSettings` («Android Providers»), MonoScript 1676, объект на 0x17bb48, payload 0x17bb7c:
  - `+0x00..+0x0b` три флага/байта, `+0x0c` count `m_Loaders` (1) -> 0 и PPtr (12 байт) -> нули. Из-за уменьшения читаемого массива Unity пишет безвредный warning `Read 68 bytes but expected 80 bytes`.

### Результат на эмуляторе (run 52308867227, API 30 x86_64 + ARM-трансляция)

- До патча XR-настроек: `Fatal signal 11` в `libOculusXRPlugin.so (OculusSystem::OculusSystem()+84)` <- `SetUserDefinedSettings+32` <- P/Invoke-трамплин в `libil2cpp.so` (0x2c74870..0x2c748f8, `blr x8` на 0x2c748e8, резолв через `il2cpp_resolve_icall` 0x13c7798).
- После патча: краша нет. Лог (PID 4099):
  - `I/IL2CPP: JNI_OnLoad`, `I/Unity: MemoryManager: Using 'Dynamic Heap' Allocator.`, `Built from '2022.3/staging'`, `Product Name: Kord`;
  - `E/Unity: A scripted object (probably UnityEngine.XR.Management.XRManagerSettings?) has a different serialization layout when loading. (Read 68 bytes but expected 80 bytes)`;
  - `I/Unity: XRGeneral Settings awakening...`, `D/Unity: loading library OVRPlugin`, `D/OVRPlugin: JNI_OnLoad`;
  - `W/Unity: The referenced script (GorillaLocomotion.DesktopTestControls) on this Behaviour is missing!`
  - `W/Unity: The referenced script on this Behaviour (Game Object 'GorillaPlayer') is missing!`
  - `E/Unity: A scripted object (probably GorillaLocomotion.DesktopTestControls?) has a different serialization layout when loading. (Read 32 bytes but expected 44 bytes)`.
- Скриншот на 80-й секунде чёрный (1880x844 PNG ~12 КБ), приложение живо (`mResumedActivity` = `UnityPlayerActivity`), сцена `level0` ещё грузилась.

### Сцена level0 (UnityPy, 209 объектов)

- `GorillaPlayer` (GO 39): MB 184 `GorillaLocomotion.DesktopTestControls` (44 байта: 3 float `9a99193e`=0.15, `00009040`=4.5, `10419a99`? — payload `000000000000000010419a99193e00009040`), MB 194 `HandStepSounds`, MB 204 `GorillaLocomotion.Player`, MB 205 `Unity.XR.CoreUtils.XROrigin`.
- `LeftHand Controller` (GO 38) MB 207 и `RightHand Controller` (GO 41) MB 206: `UnityEngine.InputSystem.XR.TrackedPoseDriver` (InputSystem 1.7.0; биндинги `<XRController>{LeftHand}/devicePosition|deviceRotation|trackingState`, `<XRController>{RightHand}/...`).
- `Main Camera` (GO 42) MB 208: `TrackedPoseDriver` (`<XRHMD>/centerEyePosition|centerEyeRotation|trackingState`) + MB 209 `ColorGrade`.
- Остальные MB: `Svyaz.RealtimeView`/`Realtime`/`AutoReconnect`/`RealtimeAvatarManager` (Normal.Realtime), `GorillaLocomotion.TagGame`, `KeyPortal`, `SceneTeleporter`, `Feast`, `KeySpawn`, `TagGoal`, `DeathZone`, `Lurker`, `LurkerSpawner`, `VRPhysicsRig.GrassField`, UI `Text`, `GraphicRaycaster`, `CanvasScaler`, `EventSystem`, `StandaloneInputModule`.
- В `global-metadata.dat` строка `DesktopTestControls` **отсутствует** (0 вхождений), `HandStepSounds`/`JoyTurn`/`Player`/`QuestRuntimeSettings` — присутствуют. Вывод: desktop-контролы вырезаны из Android-билда.
- Полезные игровые строки в metadata: `leftTrigger`, `rightTrigger`, `gripVelocity`, `gripaxis`, `gripbutton`, `gripAngularVelocity`, `gripPose`, `joystick`, `GripAxis`, `GripButton`, `GripForce`, `PrimaryButton`.

### Обновлённый emulator-скрипт в build.yml

- 15 опросов по 20 с: `screen_$i.png`, `poll.txt` (pid, размер png, последние 12 строк логов процесса по маске Unity/IL2CPP/OVRPlugin/Oculus/XRGeneral/CRASH/Fatal), останов при размере png > 40000 три опроса подряд или смерти процесса; в конце `logcat.txt` целиком и `dumpsys window`.
- Run `52310148028` (dispatch) запущен в 13:59:26 UTC; build успешен, emulator job шёл на момент паузы.

### Идеи для flat-управления (РЕАЛИЗОВАНО)

Ниже — фактическая схема, реализованная и проверенная на реальном устройстве (Android 16, arm64-v8a).

## Обновление 2026-12-28 (ночь): расшифровка OPS.Obfuscator, нативный мост и Secret FX Menu

### Расшифровка `global-metadata.dat` (OPS.Obfuscator)

Из `GlobalMetadata::Initialize` (`0x13bb550` в `libil2cpp.so`):
- Заголовок `0x000..0x168` расшифровывается побайтно `b ^ ((i + 6) & 0xFF)` (поля перемешаны).
- 7 таблиц расшифровываются в памяти по формулам `((off + k - 0x52) & 0xFF) ^ b` (режим `+`) или `((-off + k + 0x52) & 0xFF) ^ b` (режим `-`):
  1. `methods` (`0x32a2c50`): `off = hdr[0x4c] + 0x38`, `sz = hdr[0xcc]` (36 байт/запись, `+`)
  2. `properties` (`0x32a2c58`): `off = hdr[0x14] - 0x14`, `sz = hdr[0xd8]` (`-`)
  3. `stringLiteral` (`0x32a2c60`): `off = hdr[0xe4] + 0x34`, `sz = hdr[0x128]` (`+`)
  4. `string` (`0x32a2c68`): `off = hdr[0x54] - 0x34`, `sz = hdr[0x7c]` (`-`)
  5. `assemblies` (`0x32a2c70`): `off = hdr[0xe8] + 0x40`, `sz = hdr[0x34]` (`+`)
  6. `stringLiteralData` (`0x32a2c78`): `off = hdr[0x130] + 0x14`, `sz = hdr[0x48]` (`+`)
  7. `fields` (`0x32a2c80`): `off = hdr[0x44] - 0x30`, `sz = hdr[0x12c]` (`-`)
- `imagesOffset = hdr[0x64] - 0x20`, `typeDefinitionsOffset = hdr[0x10] + 0x18` (88 байт/запись).
- `s_Il2CppCodegenRegistration` (`0x12223d0`) регистрирует `g_CodeRegistration = 0x2f0ae98`, `g_MetadataRegistration = 0x2ff2a08` (63 модуля, 68 801 метод с точными RVA).

### Ключевые адреса и смещения (`Kord 0.5.5`, `libil2cpp.so` arm64-v8a)

- `s_GlobalMetadata`: `0x32a2c38`
- `GorillaLocomotion.Player` (переименован в `.gc`, TypeDefIndex 3007):
  - `+0x20 headCollider`, `+0x28 bodyCollider`, `+0x30 leftHandFollower`, `+0x38 rightHandFollower`, `+0x40 rightHandTransform`, `+0x48 leftHandTransform`, `+0x78 Rigidbody`, `+0xf4 locomotionEnabledLayers`, `+0xf8/0xf9 wasLeft/RightHandTouching`, `+0xfa disableMovement`, `+0xfb ai`.
  - `Player::Update`: `0x157f468` (ровно 16 байт, проверка `ai` + ветвление на `gc::cia` `0x157f478`).
- `UnityEngine.InputSystem.XR.TrackedPoseDriver::PerformUpdate`: `0x2bb1250` (патчится на `RET` `0xD65F03C0`).
- `Svyaz.RealtimeAvatar::mi`: `0x1497e10` (пролог `0xfc1c0fea`, копирует `LocalPlayer` `+0x48` -> `_head` `+0x30`, `_leftHand` `+0x38`, `_rightHand` `+0x40`; перехватывается для сетевых поз Secret Self-FX Menu).
- Кэшированные icall-указатели `UnityEngine.XR.InputDevices` в `.bss`:
  - `0x32a1810`: `GetDeviceAtXRNode(int node) -> uint64_t`
  - `0x32a1830`: `TryGetFeatureValue_bool(uint64_t id, Il2CppString* usage, uint8_t* out)`
  - `0x32a1838`: `TryGetFeatureValue_float(uint64_t id, Il2CppString* usage, float* out)`
  - `0x32a1840`: `TryGetFeatureValue_Vector2f(uint64_t id, Il2CppString* usage, Vec2* out)`
  - `0x32a1848`: `IsDeviceValid(uint64_t id) -> uint8_t`
- `GorillaLocomotion.PlayerList` опрашивает `MenuButton` на LeftHand (node 4); `Book`/`Flesh`/`.du` — `Grip` (float); `PrivateCode` — `TriggerButton` (bool).

### Архитектура плоского оверлея

- `flat_overlay/native/kordflat.cpp` -> `lib/arm64-v8a/libkordflat.so` (собирается NDK `aarch64-linux-android29-clang++ -static-libstdc++ -fno-exceptions -fno-rtti -Wl,-z,max-page-size=16384`).
- `flat_overlay/java/com/pangames/kord/{KordFlatActivity,KordHudView,KordBridge}.java` -> `classes2.dex` (компилируется с compile-only стабом `flat_overlay/stub/com/unity3d/player/UnityPlayerActivity.java`, в `classes2.dex` попадают только `com/pangames/kord/*.class`).
- `tools/axml_patch.py` пересобирает UTF-16LE `RES_STRING_POOL`, заменяя `com.unity3d.player.UnityPlayerActivity` на `com.pangames.kord.KordFlatActivity`.

