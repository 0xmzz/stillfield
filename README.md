# Stillfield

A seated campfire for Meta Quest. A quiet puff bends the flame. Steadier airflow uncovers the glowing coals. When the air settles, the fire catches again. The headset plays the crackle of real wood and steers the gust with your head.

Stillfield's original source code is available under the [MIT License](LICENSE). Third-party code and assets keep their own terms, listed in [Asset credits](ASSETS.md).

**[Download the Quest app](https://github.com/0xmzz/stillfield/releases/download/v1.39.1/Stillfield-Direct.apk)** · [Installation](#install-on-quest) · [Watch 6 seconds of Campfire](https://github.com/0xmzz/stillfield/releases/download/v1.39.1/Campfire.mp4)

<p align="center"><img width="520" src="docs/campfire.png" alt="Glowing logs and a fire ring on a mountain lake at dusk"></p>

The clip and image show the Quest 3 renderer with simulated puffs. **Quest 2 support is experimental.** The app selects a lighter graphics profile automatically. We have tested that profile on Quest 3 hardware. A physical Quest 2 test is still needed. The [manifest](direct/AndroidManifest.xml) targets Quest 2, Quest 3 and Quest 3S.

## Install on Quest

This is a sideloaded Android app. Once installed, it works offline on the headset. You only need the computer for installation and updates.

1. Download **[Stillfield-Direct.apk](https://github.com/0xmzz/stillfield/releases/download/v1.39.1/Stillfield-Direct.apk)** on your computer. The source ZIP is for developers.
2. Follow [Meta’s headset setup guide](https://developers.meta.com/vr/documentation/native/android/mobile-device-setup/?device=QUEST) to enable Developer Mode. This requires a verified developer account and organization membership. The guide covers the Windows USB driver.
3. Connect the headset with a USB data cable, wake it and approve USB debugging for your computer. If you already use an APK installer such as SideQuest, choose the local APK file. Otherwise use the commands below.
4. Unplug the cable. In the Quest Library, open **Unknown Sources → Stillfield Direct**. Some software versions list the package as `dev.stillfield.direct`. Choose **Stationary** if Quest asks about your play area.

### Install with ADB

Download [Android Platform Tools](https://developer.android.com/tools/releases/platform-tools), extract the archive and place the APK in the folder containing `adb`. With only the Quest connected by USB, open a terminal in that folder. In Windows PowerShell run

```powershell
.\adb.exe devices
.\adb.exe -d install -r .\Stillfield-Direct.apk
```

On macOS or Linux use

```sh
./adb devices
./adb -d install -r ./Stillfield-Direct.apk
```

The device should say `device` before installation. If it says `unauthorized`, put the headset on and check for the USB debugging prompt. [Meta’s ADB guide](https://developers.meta.com/vr/documentation/native/android/ts-adb/) covers connection issues.

## Your first Campfire session

- Sit comfortably in a clear, stationary space. Open Campfire and allow microphone access. Begin with ordinary, unforced breaths.
- A gentle exhale bends the flame and exposes warmer coals. Stronger airflow can reduce the visible flame while keeping the coals bright. When the room becomes quiet, the flame catches and then slowly settles toward embers.
- Use a quiet pause only when it feels natural. Resume with a comfortable recovery inhale whenever you want. The app estimates sound and pauses. It does not measure lung volume or prescribe a pace.
- Point a hand or controller to the right of the fire. Hold the pinch or trigger over **Tools** for about a second. You can toggle sound and the tracker, recenter the scene, switch worlds or open your session chart.
- A heart-rate strap is optional. For WHOOP, enable **HR Broadcast** in the WHOOP app, choose **Connect WHOOP** and allow nearby devices if prompted.
- A quiet breath can look like a pause. Stop and take off the headset if you feel unwell.

## What’s in this edition

The app includes the simulated fire, stereo audio, procedural worlds, the Three Skies preview and local session history. The standalone download leaves out the prerecorded films. It uses a native OpenXR renderer and a bundled local WebView for signal processing. No browser tabs, API keys or subscription are needed.

The app processes microphone input on the headset. It keeps session summaries and preferences locally and can store readings from a paired heart-rate sensor. The [Android manifest](direct/AndroidManifest.xml) requests no internet permission. Each installation starts with its own local data.

[Build and test from source](BUILD.md) · [Asset credits](ASSETS.md) · [Release files and checksums](https://github.com/0xmzz/stillfield/releases/tag/v1.39.1)
