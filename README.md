# Kord (КОГДА ЗВОНЯТ КОЛОКОЛА) → Android flat-screen port

Private working repository for porting the Oculus Quest 3 game **Kord** (`com.pangames.kord`, file `КОГДАЗВОНЯТКОЛОКОЛА.apk`) to ordinary Android phones (touchscreen, non-VR).

> Status: **in progress**. This repo is the hand-off point: everything needed to continue at home is here.
> The GitHub PAT was provided in chat for this session only and is **never** stored in this repository.

## TL;DR for continuing

1. Read [`PROMPT.md`](PROMPT.md) — the original user request and constraints.
2. Read [`docs/STATUS.md`](docs/STATUS.md) — what is done, what is blocked, exact next steps.
3. Read [`docs/TECHNICAL_NOTES.md`](docs/TECHNICAL_NOTES.md) — APK internals, paths, hashes, findings.
4. Tools/scripts are in [`tools/`](tools/). The OpenXR stub experiment is in [`fake_openxr/`](fake_openxr/).

## Game facts

| Field | Value |
|---|---|
| File | `C:\Users\Школьник\Documents\КОГДАЗВОНЯТКОЛОКОЛА.apk` |
| Package | `com.pangames.kord` |
| App name / version | `Kord` / `0.5.5` (versionCode `6`) |
| Engine | Unity `2022.3.41f1`, IL2CPP, arm64-v8a only, Vulkan (Graphics API 21) |
| Min / target SDK | 29 / 34 |
| Size | 221,910,216 bytes |
| App entry | `com.unity3d.player.UnityPlayerActivity` |
| XR stack | Oculus XR Plugin (`libOculusXRPlugin.so`, `libOVRPlugin.so`), OpenXR loader present, `boot.config` has `xrsdk-pre-init-library=OculusXRPlugin` |
| Obfuscation | `OPS.Obfuscator.dll`; `global-metadata.dat` starts with non-standard bytes (`7e 07 08 09 ...`, no `af 1b b1 fa` magic) → Il2CppDumper reports "Metadata file not found or encrypted" |
| Scenes | 10 levels: main scene, FUcked scene, monument, kids party, lair, tiling, book, courtyard, household, Heaven |
| Promising finding | `GorillaLocomotion.DesktopTestControls` class exists in the build (plus `GorillaLocomotion.TagGame`, `Player`, `VRPhysicsRig`, etc.) |

## Suggested porting strategy

**Fast path — patch the original Unity APK into flat Android mode:**

1. Make the APK installable on a phone: remove `android.hardware.vr.headtracking` required feature (or set `required=false`), remove VR intent category / `vr_only` metadata, allow touchscreen.
2. Disable/replace XR startup so Unity renders mono to the phone screen (edit `boot.config`: remove `xrsdk-pre-init-library`, XR keys; test with and without a stubbed `libopenxr_loader.so` / OVR stubs).
3. Get the player rig + camera working without a headset (use `DesktopTestControls` or inject touch/gamepad → Unity Input System / XR input mapping).
4. Build a test APK and run it on a real phone or a GitHub Actions Android emulator (see `docs/STATUS.md`).
5. If patching IL2CPP logic is required, first recover/decrypt the metadata header (see notes) or patch at native level.

**Fallback — new lightweight Unity/Godot/WebView flat game** using extracted assets (UnityPy can already read merged serialized files/scenes).

## Environment used

- Windows 10/11 laptop, no Android SDK/JDK/NDK/git installed initially.
- `adb` exists at `C:\Users\Школьник\Downloads\platform-tools-latest-windows\platform-tools\adb.exe` (no device attached in session).
- Portable Python 3.12 + `androguard`, `UnityPy`, `lief`, `capstone` were installed under `%TEMP%\opencode\pytools`.
- Portable .NET 7 runtime + Il2CppDumper under `C:\Users\Public\kordtools` (not in repo).
- GitHub Actions (`ubuntu-latest`, Android SDK/NDK preinstalled) is the recommended build farm.
