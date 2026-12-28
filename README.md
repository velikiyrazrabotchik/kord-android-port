<div align="center">

# Kord — Android Flat-Screen Port

**Unofficial flat-screen Android port of the Meta Quest VR game _Kord (КОГДА ЗВОНЯТ КОЛОКОЛА)_ by PanGames.**

[![Platform](https://img.shields.io/badge/Android-10%2B%20(arm64--v8a)-3DDC84?logo=android&logoColor=white)](#installation)
[![Graphics](https://img.shields.io/badge/Renderer-Vulkan-AC162C?logo=vulkan&logoColor=white)](#requirements)
[![Target Game](https://img.shields.io/badge/Kord-v0.5.5-7C3AED)](#requirements)
[![CI Build](https://github.com/velikiyrazrabotchik/kord-android-port/actions/workflows/build.yml/badge.svg)](https://github.com/velikiyrazrabotchik/kord-android-port/actions/workflows/build.yml)
[![Telegram](https://img.shields.io/badge/Telegram-@k99enchannel-26A5E4?logo=telegram&logoColor=white)](https://t.me/k99enchannel)

Play Kord on ordinary Android phones without a VR headset — complete with multi-touch controls, live online multiplayer (`Svyaz`), Push-to-Talk voice chat, and an Emotes & Camera menu.

</div>

---

## Features

- **Native Flat-Screen Rendering** — Full Vulkan 3D rendering on standard Android phones with edge-to-edge display cutout support and zero VR headset dependency.
- **Responsive Multi-Touch Controls** — Floating virtual joystick, smooth touch-drag camera look with 3 sensitivity levels, coyote-time jumping, Gorilla wall-climb bounces, sprint toggle, and dual virtual hand grabbing.
- **Full Online Multiplayer (`Svyaz`)** — Joins standard public and private rooms alongside Quest players, with a one-tap **Rejoin** button if your connection drops.
- **Push-to-Talk Voice Chat** — Built-in microphone permission handling and instant zero-latency **Push-to-Talk** (`TALK` button muted by default; optional switch to Open Mic inside the FX drawer).
- **Virtual XR Input Emulation** — Emulates Quest `Grip`, `Trigger`, and `MenuButton` inputs so in-game `PlayerList`, books, keys, toys, and laser UI buttons work seamlessly from touchscreen controls.
- **Emotes & Camera Drawer** — 18 stackable avatar poses, animations, and local camera views (`Selfie Cam`, `3rd Person`, `Invert Cam`, `T-Pose`, `Wave`, `Clap`, `Dance`, `Naruto Run`, `Helicopter`, `Exorcist`, `Bobblehead`, and more), synced cleanly over multiplayer.

---

## Installation

1. Open the [**Releases**](https://github.com/velikiyrazrabotchik/kord-android-port/releases) page and download the latest `Kord-Android-v0.5.5-flat.apk`.
2. Install the APK on your Android phone (enable *Install unknown apps* if prompted).
3. Launch **Kord** and allow **Microphone** permission when asked so voice chat works.

### Requirements

| Requirement | Minimum |
|---|---|
| OS | Android 10 (API 29) or newer |
| Architecture | `arm64-v8a` (64-bit ARM) |
| Graphics API | Vulkan 1.1+ |
| Base Game Version | `com.pangames.kord` v0.5.5 (`versionCode 6`) |

---

## Controls

| Control | Action |
|---|---|
| **Left screen drag** | Floating virtual joystick (walk / strafe) |
| **Right screen drag** | Look around (yaw & pitch) |
| **`JUMP`** | Jump — tap while facing a wall or tree for wall-climb bounce |
| **`R-GRAB` / `L-GRAB`** | Extend right / left hand to crosshair + Grip & Trigger (grab items, press buttons) |
| **`RUN`** | Toggle sprint & boosted jump |
| **`TALK`** | Hold to speak (Push-to-Talk, muted when released) |
| **`MENU`** | Open / close the in-game `PlayerList` |
| **`HUD` / `SHOW`** | Hide or restore all on-screen controls |
| **`SENS 1–3`** | Cycle look sensitivity |
| **`FX`** | Open **Emotes & Camera** drawer (`PTT`/`OPEN` mic switch, `Reset`, 18 poses & camera modes) |
| **`REJOIN`** | Disconnect and cleanly reconnect to multiplayer |

---

## Architecture

This port keeps the original Unity game binary and assets intact, patching only the VR startup blockers and injecting a lightweight native + Java overlay:

```text
flat_overlay/
├── native/kordflat.cpp                    # arm64-v8a native bridge (libkordflat.so)
├── java/com/pangames/kord/
│   ├── KordFlatActivity.java              # Main Activity (immersive mode, mic permission, HUD host)
│   ├── KordHudView.java                   # Multi-touch HUD, Push-to-Talk & Emotes drawer
│   └── KordBridge.java                    # JNI bridge to libkordflat.so
└── stub/com/unity3d/player/
    └── UnityPlayerActivity.java           # Compile-only stub (excluded from classes2.dex)

tools/
├── axml_patch.py                          # Binary AndroidManifest.xml patcher (no apktool needed)
├── patch_apk_raw.py                       # Manifest, boot.config, XR settings & overlay injector
├── emulator_smoke.sh                      # Automated Android emulator launch & logcat verification
└── inspect_*.py / merge_unity_splits.py   # APK & Unity asset inspection utilities

docs/
├── STATUS.md                              # Verified port status & hardware test summary
└── TECHNICAL_NOTES.md                     # IL2CPP reverse-engineering notes, offsets & RVAs
```

### How It Works

1. **Manifest & XR Unblocking (`tools/patch_apk_raw.py`, `tools/axml_patch.py`)**
   - Strips Quest-only manifest tags (`android.hardware.vr.headtracking`, `com.oculus.intent.category.VR`, `vr_only`, `focusaware`, `supportedDevices`) and redirects the launcher Activity to `com.pangames.kord.KordFlatActivity`.
   - Removes `xrsdk-pre-init-library` and `xr-*` keys from `boot.config`.
   - Disables `XRGeneralSettings.m_InitOnStartup` and clears `XRManagerSettings.m_Loaders` in `globalgamemanagers.assets` so `libOculusXRPlugin.so` never initializes on non-Quest devices.
2. **Native Runtime Bridge (`libkordflat.so`)**
   - Patches `TrackedPoseDriver::PerformUpdate` to `RET` so flat camera and virtual hands stay under touch control.
   - Hooks `GorillaLocomotion.Player::Update` for smooth movement, jumping, wall-climb bounces, hand animation, Push-to-Talk mic gating, and room reconnects.
   - Hooks `UnityEngine.XR.InputDevices` icall pointers in `.bss` to emulate `IsTracked`, `UserPresence`, `MenuButton`, `Grip`, and `Trigger`.
   - Hooks `Svyaz.RealtimeAvatar::mi` to apply Emotes & Camera poses to the networked avatar while keeping all transforms within standard VR reach bounds.

---

## Building From Source

### GitHub Actions (Recommended)

Workflow [`.github/workflows/build.yml`](.github/workflows/build.yml) automatically builds:
- **`kord-flat-overlay`** — `libkordflat.so` (Android NDK arm64-v8a, statically linked `libstdc++`, 16 KB page aligned) + `classes2.dex` (`javac --release 11` + `d8`).
- **`kord-flat-apk`** — Patched, zipaligned, and signed `Kord-Android-v0.5.5-flat.apk`.

### Local Patching

With the original `KORD_ORIGINAL.apk` and compiled `libkordflat.so` + `classes2.dex`:

```bash
python3 tools/patch_apk_raw.py KORD_ORIGINAL.apk Kord-unsigned.apk \
  --classes2 classes2.dex \
  --native-lib libkordflat.so

zipalign -f -p 4 Kord-unsigned.apk Kord-aligned.apk
apksigner sign --ks my.keystore --out Kord-Android-v0.5.5-flat.apk Kord-aligned.apk
```

---

## Community & Updates

Follow updates, new builds, and news on Telegram: **[@k99enchannel](https://t.me/k99enchannel)**

## Documentation

- [Port Status & Hardware Verification](docs/STATUS.md)
- [Technical Notes & IL2CPP Reference](docs/TECHNICAL_NOTES.md)

## Disclaimer

This is an unofficial community compatibility port. No proprietary game assets or original APK binaries are tracked in git history. All rights to **Kord** belong to PanGames.
