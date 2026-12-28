# Kord (КОГДА ЗВОНЯТ КОЛОКОЛА) → Android flat-screen port

Working repository for porting the Oculus Quest 3 game **Kord** (`com.pangames.kord`) to ordinary arm64-v8a Android phones with touchscreen controls, full multiplayer (`Svyaz`) & voice chat compatibility, and a Secret Self-FX Menu.

> Status: **Playable on real arm64 Android hardware!** Verified on Android 16 (arm64-v8a, Vulkan): 3D rendering, flat movement/look/jump/wall-climb, virtual hands & XR input emulation, live multiplayer rooms, microphone voice chat, and Secret Self-FX Menu all work.

## Quick Overview

- [`flat_overlay/native/kordflat.cpp`](flat_overlay/native/kordflat.cpp) — arm64-v8a native bridge (`libkordflat.so`): hooks `Player::Update`, `TrackedPoseDriver::PerformUpdate`, `Svyaz.RealtimeAvatar::mi`, and `UnityEngine.XR.InputDevices` icalls.
- [`flat_overlay/java/com/pangames/kord/`](flat_overlay/java/com/pangames/kord/) — `KordFlatActivity`, `KordHudView`, `KordBridge` (`classes2.dex`): multi-touch joystick, camera look, `JUMP`, `L-GRAB`, `R-GRAB`, `RUN`, `MENU`, `★ FX` Secret Self-FX Menu, and `RECORD_AUDIO` permission request.
- [`tools/axml_patch.py`](tools/axml_patch.py) & [`tools/patch_apk_raw.py`](tools/patch_apk_raw.py) — binary `AndroidManifest.xml`, `boot.config`, `globalgamemanagers.assets` XR-disable patcher and overlay injector (no apktool required).
- [`.github/workflows/build.yml`](.github/workflows/build.yml) — builds `libkordflat.so` + `classes2.dex` (`kord-flat-overlay`) and signs full `Kord-Flat-debug.apk` (`kord-flat-apk`), plus optional emulator smoke test.
- [`docs/STATUS.md`](docs/STATUS.md) & [`docs/TECHNICAL_NOTES.md`](docs/TECHNICAL_NOTES.md) — full technical breakdown, OPS.Obfuscator metadata decryption details, verified IL2CPP RVAs, and build notes.

## Controls on Phone

- **Left bottom area:** floating virtual joystick (walk / strafe)
- **Right empty area:** touch drag to look around (yaw + pitch)
- **JUMP:** jump (tap while facing a wall/tree for Gorilla wall-climb!)
- **R-GRAB / L-GRAB:** reach right/left hand to the center crosshair + Grip + Trigger (grab books/keys/toys, press buttons, click `PrivateCode` laser UI)
- **RUN:** toggle sprint + boosted jump
- **MENU:** opens/closes `PlayerList` (LeftHand `MenuButton`)
- **HUD / S:1-3 / ★ FX:** hide HUD, cycle look sensitivity, open Secret Self-FX Menu (18 stackable avatar poses/contortions synced over multiplayer + `Selfie Cam`, `3rd Person`, `Invert Cam`, `Moon Jump`)
