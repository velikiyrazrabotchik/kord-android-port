# Статус порта Kord (Quest 3 -> Android) — 2026-12-28

## Что уже сделано (РАБОЧИЙ ПЛОСКИЙ ПОРТ + МУЛЬТИПЛЕЕР + ВОЙС + SECRET FX MENU)

- [x] Оригинальный APK `Kord 0.5.5` (`com.pangames.kord`, Unity 2022.3.41f1, IL2CPP, arm64-v8a) залит в приватный release `base-apk/KORD_ORIGINAL.apk` (SHA-256 `0159fe2c…c3239`, 221 910 216 байт). Оригинал не изменялся.
- [x] **Снята обфускация `OPS.Obfuscator`** с `global-metadata.dat` и `libil2cpp.so`:
  - расшифрован 360-байтный заголовок (XOR `(i + 6) & 0xFF`) и все 7 зашифрованных таблиц (`methods`, `properties`, `stringLiteral`, `string`, `assemblies`, `stringLiteralData`, `fields`);
  - найдены `g_CodeRegistration` (`0x2f0ae98`), `g_MetadataRegistration` (`0x2ff2a08`) и построена полная таблица из 68 801 метода `libil2cpp.so`;
  - определены реальные классы (`GorillaLocomotion.Player` -> `.gc`, `JoyTurn` -> `.gb`, `Svyaz.RealtimeAvatar::mi`, `UnityEngine.XR.InputDevices` icall-слоты в `.bss`).
- [x] **Raw-патч APK + инъекция плоского слоя** (`tools/axml_patch.py`, `tools/patch_apk_raw.py`):
  - бинарный `AndroidManifest.xml`: удалены VR-only объявления (`android.hardware.vr.headtracking`, `com.oculus.intent.category.VR`, `focusaware`, `vr_only`, `supportedDevices`) и заменена главная Activity `com.unity3d.player.UnityPlayerActivity` -> `com.pangames.kord.KordFlatActivity` (с корректной пересборкой UTF-16LE `RES_STRING_POOL`);
  - `boot.config`: удалены `xrsdk-pre-init-library` и все `xr-*` ключи;
  - `globalgamemanagers.assets.split*`: отключён XR-инит в `XRGeneralSettings` и очищен список лоадеров `XRManagerSettings`;
  - добавлены `classes2.dex` и `lib/arm64-v8a/libkordflat.so`.
- [x] **Нативный ARM64-мост (`flat_overlay/native/kordflat.cpp` -> `libkordflat.so`)**:
  - статическая линковка с `libstdc++` (`-static-libstdc++ -fno-exceptions -fno-rtti -Wl,-z,max-page-size=16384`, зависимости только `libc/libm/libdl/liblog`);
  - отключает `TrackedPoseDriver::PerformUpdate` (`0x2bb1250`), чтобы камера и руки не сбрасывались;
  - перехватывает `GorillaLocomotion.Player::Update` (`0x157f468` -> `gc::cia` `0x157f478`): плавный обзор камеры (yaw/pitch), ходьба/бег через `Rigidbody`, прыжок с coyote-time/буфером + паркур-отскок от стен (wall-climb), анимация и вытягивание виртуальных рук к центру прицела;
  - подменяет 5 `.bss` icall-указателей `UnityEngine.XR.InputDevices` (`0x32a1810..0x32a1848`): эмулирует `IsTracked`, `UserPresence`, `MenuButton` (`PlayerList`), `Grip` (`Book`/`Flesh`/ключи/игрушки), `GripButton`, `Trigger`, `TriggerButton` (`PrivateCode`/лазер-UI);
  - перехватывает `Svyaz.RealtimeAvatar::mi` (`0x1497e10`): применяет 18 комбинируемых эффектов **Secret Self-FX Menu** (выворот головы, 360° Экзорцист, сломанная шея, длинные руки, скрученные руки, вертолёт, T-Pose, глитч-тряска, ползание крабом, парящая голова, паника, танец, кручение тела, `Selfie Cam`, `3rd Person`, `Invert Cam`, `Moon Jump`) прямо к сетевому локальному аватару — эффекты видны всем игрокам в мультиплеере!
- [x] **Экранный мультитач-HUD (`flat_overlay/java/com/pangames/kord/` -> `classes2.dex`)**:
  - `KordFlatActivity` (наследует `UnityPlayerActivity`): запускает нативный мост, запрашивает разрешение микрофона `RECORD_AUDIO` для войс-чата, включает immersive fullscreen и добавляет `KordHudView`;
  - `KordHudView`: плавающий левый джойстик, свайп обзора справа, кнопки `JUMP`, `R-GRAB`, `L-GRAB`, `RUN`, `MENU`, переключение чувствительности `S:1/2/3`, скрытие `HUD`, прицел и кнопка `★ FX` для секретного меню.
- [x] **Проверено на реальном arm64-телефоне (`V2453A`, Android 16 SDK 36, Vulkan 1.3)**:
  - чистый 3D-рендер Vulkan в ландшафте `2400x1080`;
  - все хуки (`TrackedPoseDriver=1 Player::Update=1 Avatar::mi=1`, XR icalls) встают без ошибок;
  - ходьба, поворот камеры, прыжки, руки и HUD работают вживую;
  - **мультиплеер (`Svyaz`) работает:** подключение к живым комнатам `main_scene-v0_5_5` (`158.69.191.131:27015`, 10–12 игроков в комнате), `MetaLicense` не блокирует не-Quest сборку;
  - **войс-чат (`AudioRecord`, 16 кГц) успешно запускается** после выдачи `RECORD_AUDIO`.
- [x] **GitHub Actions (`.github/workflows/build.yml`)**:
  - job `build-overlay`: собирает `libkordflat.so` (NDK arm64) + `classes2.dex` (`javac` + `d8`), артефакт `kord-flat-overlay`;
  - job `build`: патчит `KORD_ORIGINAL.apk`, инжектит оверлей, выравнивает и подписывает `Kord-Flat-debug.apk` (последний успешный прогон `52349793346`, артефакт `kord-flat-apk` id `18073525761`);
  - job `emulator`: исправлен скрипт `tools/emulator_smoke.sh` (прогон `52344133293` прошёл успешно).

## Возможные дальнейшие улучшения (по фидбеку игрока)

- При необходимости подстроить баланс скорости/прыжка/чувствительности или добавить кнопку быстрого сброса камеры / Mute микрофона прямо на HUD.
- Протестировать все 10 сцен (`FUcked scene`, `monument`, `kids party`, `lair`, `tiling`, `book`, `courtyard`, `household`, `Heaven`) на предмет специфических VR-интеракций.
- При желании оформить релизный тег на GitHub с подписанным APK.
