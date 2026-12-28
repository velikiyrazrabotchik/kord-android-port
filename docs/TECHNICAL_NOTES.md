# Технические заметки по APK Kord (`v0.5.5`)

## Базовый APK и ключевые бинарники

| Объект | Размер | SHA-256 |
|---|---:|---|
| Исходный APK (`Kord 0.5.5`, `versionCode 6`) | 221 910 216 | `0159fe2c6e6366ad32ab365fb48c418746c1b3683bb888d4280c02e3dffc3239` |
| `classes.dex` | 134 224 | `59890fbc04f0d73692272ef5b3711f8f6a8ad1d0f18c2b2424c33ed1f99f74a5` |
| `lib/arm64-v8a/libopenxr_loader.so` | 431 224 | `4c8e221610dc4f8499ca6588d0d33f95d64a2edf8d6f17a5ac21fbd1fb58745d` |
| `lib/arm64-v8a/libOculusXRPlugin.so` | 2 749 432 | `28f370e0babe50eb344a52a9842b60f457524d711a350b8e2e51674e60b0c8ba` |
| `lib/arm64-v8a/libOVRPlugin.so` | 3 702 472 | `25c258d5b34ccb966d86a4e6dab60e61a456c1131319690a8f4e4ea637d49e70` |
| `lib/arm64-v8a/libil2cpp.so` | 53 018 240 | arm64-v8a IL2CPP (Unity `2022.3.41f1`) |
| `assets/bin/Data/Managed/Metadata/global-metadata.dat` | 9 502 512 | Защищён `OPS.Obfuscator` |

## Манифест и `boot.config`

- Пакет: `com.pangames.kord`, `minSdk 29`, `targetSdk 34`, Vulkan (`m_GraphicsAPIs=[21]`).
- Права: `INTERNET`, `RECORD_AUDIO`, `MODIFY_AUDIO_SETTINGS`.
- Блокеры установки и запуска на обычном Android:
  - `AndroidManifest.xml`: `android.hardware.vr.headtracking` (`required=true`), `com.oculus.intent.category.VR`, `com.oculus.vr.focusaware`, `com.samsung.android.vr.application.mode=vr_only`, `com.oculus.supportedDevices`.
  - `boot.config`: `xrsdk-pre-init-library=OculusXRPlugin` и ключи `xr-*`.
  - `globalgamemanagers.assets` (`.split0` + `.split1`):
    - `XRGeneralSettings` (`"Android Settings"`, `0x17bee8`, payload `0x17bf18`): `m_LoaderManagerInstance` (`+0x00..+0x0b`) и `m_InitOnStartup` (`+0x0c`) обнуляются.
    - `XRManagerSettings` (`"Android Providers"`, `0x17bb48`, payload `0x17bb7c`): `m_Loaders` count (`+0x0c`) и PPtr обнуляются (иначе `libOculusXRPlugin.so` падает с `SIGSEGV` в `OculusSystem::OculusSystem()`).

## Сцены и устройство Unity-сборки

- Сцены в `BuildSettings`: `main scene`, `FUcked scene`, `monument`, `kids party`, `lair`, `tiling`, `book`, `courtyard`, `household`, `Heaven`.
- Сетевой стек: `Svyaz` (переименованный `Normal.Realtime` поверх `LiteNetLib`), голос передаётся через Opus (`Concentus.Structs.OpusEncoder`) с 16 кГц `AudioRecord`.
- `GorillaLocomotion.DesktopTestControls` присутствует как ссылка в сцене `level0`, но вырезан из Android-сборки (`global-metadata.dat` его не содержит).

## Расшифровка `global-metadata.dat` (`OPS.Obfuscator`)

Из `GlobalMetadata::Initialize` (`0x13bb550` в `libil2cpp.so`):
- Заголовок `0x000..0x168`: побайтовый XOR `b ^ ((i + 6) & 0xFF)` (поля таблицы перемешаны).
- 7 таблиц расшифровываются по формулам `((off + k - 0x52) & 0xFF) ^ b` (`+`) или `((-off + k + 0x52) & 0xFF) ^ b` (`-`):
  1. `methods` (`0x32a2c50`): `off = hdr[0x4c] + 0x38`, `sz = hdr[0xcc]` (36 байт/запись, `+`)
  2. `properties` (`0x32a2c58`): `off = hdr[0x14] - 0x14`, `sz = hdr[0xd8]` (`-`)
  3. `stringLiteral` (`0x32a2c60`): `off = hdr[0xe4] + 0x34`, `sz = hdr[0x128]` (`+`)
  4. `string` (`0x32a2c68`): `off = hdr[0x54] - 0x34`, `sz = hdr[0x7c]` (`-`)
  5. `assemblies` (`0x32a2c70`): `off = hdr[0xe8] + 0x40`, `sz = hdr[0x34]` (`+`)
  6. `stringLiteralData` (`0x32a2c78`): `off = hdr[0x130] + 0x14`, `sz = hdr[0x48]` (`+`)
  7. `fields` (`0x32a2c80`): `off = hdr[0x44] - 0x30`, `sz = hdr[0x12c]` (`-`)
- `s_Il2CppCodegenRegistration` (`0x12223d0`): `g_CodeRegistration = 0x2f0ae98`, `g_MetadataRegistration = 0x2ff2a08` (63 модуля, 68 801 метод).

## Проверенные RVA и смещения (`Kord 0.5.5`, `libil2cpp.so` arm64-v8a)

### Основные хуки и синглтоны

| Символ | RVA / смещение | Назначение |
|---|---|---|
| `s_GlobalMetadata` | `0x32a2c38` | Индикатор инициализации IL2CPP |
| `TrackedPoseDriver::PerformUpdate` | `0x2bb1250` | Патчится на `RET` (`0xD65F03C0`) |
| `GorillaLocomotion.Player::Update` (`.gc`) | `0x157f468` | 16-байтная обёртка → `gc::cia` (`0x157f478`); перехватывается для плоского управления |
| `Svyaz.RealtimeAvatar::mi` | `0x1497e10` | Копирование `LocalPlayer` → сетевые трансформы аватара; перехватывается для Emotes & Camera |
| `Svyaz.Realtime` `TypeInfo` | `0x3139af8` | `staticFields (+0xb8)` → `Instance (+0x18)`, `isConnected (+0xa0)` |
| `Svyaz.Realtime::kr()` / `kyh()` | `0x1483f80` / `0x14856cc` | Connect / Disconnect для кнопки `REJOIN` |
| Voice controller (`.be`) `TypeInfo` | `0x313c300` | `staticFields (+0xb8)` → `Mine (+0x10)`; на экземпляре `+0x49` — локальный mute (`cpe`), `+0x44` — уровень голоса |

### Кэшированные icall-указатели `UnityEngine.XR.InputDevices` (`.bss`)

- `0x32a1810`: `GetDeviceAtXRNode(int node) -> uint64_t`
- `0x32a1830`: `TryGetFeatureValue_bool(uint64_t id, Il2CppString* usage, uint8_t* out)`
- `0x32a1838`: `TryGetFeatureValue_float(uint64_t id, Il2CppString* usage, float* out)`
- `0x32a1840`: `TryGetFeatureValue_Vector2f(uint64_t id, Il2CppString* usage, Vec2* out)`
- `0x32a1848`: `IsDeviceValid(uint64_t id) -> uint8_t`

### Смещения полей `GorillaLocomotion.Player` (`.gc`, TypeDefIndex 3007)

- `+0x20` `headCollider`, `+0x28` `bodyCollider` (`Capsule`, дочерний объект `Main Camera` в `(0, -0.24, -0.06)`)
- `+0x30` `leftHandFollower`, `+0x38` `rightHandFollower`
- `+0x40` `rightHandTransform`, `+0x48` `leftHandTransform`
- `+0x78` `Rigidbody`, `+0xf4` `locomotionEnabledLayers`
- `+0xf8` / `+0xf9` `wasLeft/RightHandTouching`, `+0xfa` `disableMovement`, `+0xfb` `ai`

### Архитектура оверлея

- `flat_overlay/native/kordflat.cpp` → `lib/arm64-v8a/libkordflat.so` (`aarch64-linux-android29-clang++ -static-libstdc++ -fno-exceptions -fno-rtti -Wl,-z,max-page-size=16384`).
- `flat_overlay/java/com/pangames/kord/{KordFlatActivity,KordHudView,KordBridge}.java` → `classes2.dex` (собирается с compile-only стабом `UnityPlayerActivity.java`, в `classes2.dex` включаются только `com/pangames/kord/*.class`).
- `tools/axml_patch.py` пересобирает UTF-16LE `RES_STRING_POOL`, заменяя `com.unity3d.player.UnityPlayerActivity` на `com.pangames.kord.KordFlatActivity`.
