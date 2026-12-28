# Статус порта Kord (Quest 3 → Android)

## Текущее состояние: v1.0.0 — полностью играбельный релиз

Порт проверен на реальном arm64-смартфоне (`V2453A`, Android 16 / SDK 36, Vulkan 1.3, 2400×1080): чистый 3D-рендер, мультитач-управление, онлайн-мультиплеер (`Svyaz`), голосовой чат с Push-to-Talk и меню эмоций/камеры работают стабильно.

### Реализованные компоненты

- [x] **Патч APK без `apktool`** ([`tools/axml_patch.py`](../tools/axml_patch.py), [`tools/patch_apk_raw.py`](../tools/patch_apk_raw.py)):
  - бинарный `AndroidManifest.xml`: удалены VR-only объявления (`android.hardware.vr.headtracking`, `com.oculus.intent.category.VR`, `focusaware`, `vr_only`, `supportedDevices`), главная Activity перенаправлена на `com.pangames.kord.KordFlatActivity` с пересборкой UTF-16LE `RES_STRING_POOL`;
  - `boot.config`: удалены `xrsdk-pre-init-library` и все `xr-*` ключи;
  - `globalgamemanagers.assets`: отключён автозапуск XR в `XRGeneralSettings` и очищен список провайдеров `XRManagerSettings`;
  - инъекция `classes2.dex` и `lib/arm64-v8a/libkordflat.so`.
- [x] **Нативный мост `libkordflat.so`** ([`flat_overlay/native/kordflat.cpp`](../flat_overlay/native/kordflat.cpp)):
  - статическая линковка с `libstdc++` (`-static-libstdc++ -fno-exceptions -fno-rtti -Wl,-z,max-page-size=16384`, зависимости только системные `libc/libm/libdl/liblog`);
  - отключение `TrackedPoseDriver::PerformUpdate` (`0x2bb1250`);
  - перехват `GorillaLocomotion.Player::Update` (`0x157f468` → `gc::cia` `0x157f478`): плавный обзор камеры (yaw/pitch), ходьба/бег через `Rigidbody`, прыжок с coyote-time/буфером, отскок от стен (wall-climb) и анимация виртуальных рук;
  - эмуляция 5 icall-функций `UnityEngine.XR.InputDevices` (`0x32a1810..0x32a1848`): `IsTracked`, `UserPresence`, `MenuButton`, `Grip`, `GripButton`, `Trigger`, `TriggerButton`;
  - **Push-to-Talk** через локальный голосовой контроллер (`.be::Mine`, `TypeInfo 0x313c300`, флаг мьюта `+0x49`) — микрофон замьючен по умолчанию и мгновенно активируется при удержании `TALK` без перезапуска `AudioRecord`;
  - чистое переподключение к комнате (`Svyaz.Realtime::kyh()` + `kr()`, `TypeInfo 0x3139af8`);
  - перехват `Svyaz.RealtimeAvatar::mi` (`0x1497e10`): 18 комбинируемых поз/анимаций и режимов камеры (`Selfie Cam`, `3rd Person`, `Invert Cam`) с жёстким ограничением смещений в пределах стандартной VR-физики.
- [x] **Экранный мультитач-HUD `classes2.dex`** ([`flat_overlay/java/com/pangames/kord/`](../flat_overlay/java/com/pangames/kord/)):
  - `KordFlatActivity`: полноэкранный режим с поддержкой выреза камеры (`LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES`), запрос `RECORD_AUDIO`, сброс удерживаемых кнопок при сворачивании (`onPause`);
  - `KordHudView`: плавающий левый джойстик, свайп-обзор, `JUMP`, `R-GRAB`, `L-GRAB`, `RUN`, `MENU`, выделенная кнопка `TALK` (Push-to-Talk с векторным индикатором микрофона), верхняя панель `HUD` / `SENS 1–3` / `FX` / `REJOIN` и компактная панель `Emotes & Camera` с переключателем режима `PTT` / `OPEN`.
- [x] **CI/CD и релизы** ([`.github/workflows/build.yml`](../.github/workflows/build.yml)):
  - автоматическая сборка `libkordflat.so` + `classes2.dex` (`kord-flat-overlay`) и подписанного APK (`Kord-Android-v0.5.5-flat.apk`);
  - опциональный smoke-тест на Android-эмуляторе ([`tools/emulator_smoke.sh`](../tools/emulator_smoke.sh)).
