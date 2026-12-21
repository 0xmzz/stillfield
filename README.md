# Stillfield

Stillfield is free. Anyone can use, modify and share the original code under the [MIT license](LICENSE). Keep the license notice with copies. [Third-party assets](ASSETS.md) and the Meta Platform SDK have separate terms.

**What's available**
The source on this branch is **1.67**. The download below is the older **Stillfield Direct 1.64** for adult testers. It predates the guide and profile checks. The free Meta Early Access listing is still in draft.

**In 1.67**, short captions below the tracker explain normal breathing, stronger and softer breaths, quiet moments, the returning breath, release and rest. Follow your own pace. No pause or breath count is required. The microphone estimates relative sound strength, not lung volume. In Tools, cycle through **Numbers only**, **Hide tracker** and **Show guide**.

The Meta edition starts with an ambient campfire. Only confirmed teen and adult profiles can use interactive tracking. Child and unconfirmed profiles stay in ambient mode without microphone, pulse tracking or journaling. [Build the current source](BUILD.md).

A seated campfire on a sheltered shore for Meta Quest. Aim a gentle puff at the logs and watch the flame bend, exposing the coals. When the air settles, the fire catches again. The logs split as they burn, and embers lift from the wood.

**Ember Tide** opens on a moonlit cove. Look up for the aurora, then follow the turquoise glow as a wave rolls over the rock shelf. Rain passes over the water between three ridges of cliffs. The same fire also has a quieter setting, **Campfire**, with a darker sky and natural surf.

**[Download Stillfield Direct 1.64 for Quest 2, Quest 3 or Quest 3S](https://github.com/0xmzz/stillfield/releases/download/v1.64.0/Stillfield-Direct.apk)** · [Install](#install-on-quest) · [Watch five seconds of surf](https://github.com/0xmzz/stillfield/releases/download/v1.64.0/Ember-Tide.mp4)

<p align="center"><img width="900" src="docs/ember-tide.png" alt="Firelight on a breaking turquoise wave between three ridges of dark cliffs"></p>

**Quest 2** uses the same APK. The compact profile turns on automatically. It keeps both scenes, the hand and controller controls, sound, breath tracking and optional heart rate. It renders fewer spray particles and a lighter ocean and flame simulation. We exercised this profile on a Quest 3. Physical Quest 2 performance and microphone response still need testing. [See the compact preview](docs/compact.png).

[Look up at the aurora](docs/aurora.png) · [See the original Campfire with sound](docs/campfire.mp4)

The new video is a silent single-eye capture from the Quest 3 renderer. The headset plays stereo audio and lets you look around. The original code is available under the [MIT License](LICENSE). Third-party materials retain their own [asset terms](ASSETS.md).

## Install on Quest

These instructions apply to Direct 1.64. The Meta edition uses a separate package.

**Updating from an earlier public release?** Install over it with the same icon and keep your saved sessions. If you have a separate edition with a personal film library, keep that edition on your headset. The public APK uses the same package name and replaces its app content.

This is a sideloaded Android app. Once installed, it works offline on the headset. You only need the computer for installation and updates.

1. Download **[Stillfield-Direct.apk](https://github.com/0xmzz/stillfield/releases/download/v1.64.0/Stillfield-Direct.apk)** on your computer. The source ZIP is for developers.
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

- Sit comfortably in a clear, stationary space. Open Stillfield Direct and allow microphone access. Begin with ordinary, unforced breaths.
- A gentle exhale bends the flame and exposes warmer coals. Stronger airflow can reduce the visible flame while keeping the coals bright. When the room becomes quiet, the flame catches and then slowly settles toward embers.
- Use a quiet pause only when it feels natural. Resume with a comfortable recovery inhale whenever you want. The app estimates sound and pauses. It does not measure lung volume or prescribe a pace.
- Point a hand or controller to the right of the fire. Aim at **Tools** and pinch once or tap the trigger. You can toggle sound and the tracker, recenter the scene, switch worlds or open your session chart.
- Choose **Tools → Worlds**. The bottom row switches between **Campfire** and **Ember Tide** without restarting the set. The app remembers your choice.
- For an optional live pulse and a chart across sets, [connect a heart sensor](#connect-a-heart-sensor) before your first set.
- A quiet breath can look like a pause. Stop and take off the headset if you feel unwell.

## Connect a heart sensor

Stillfield reads one sensor at a time over the standard Bluetooth Low Energy Heart Rate Service. It connects directly to the headset. No Garmin or WHOOP account sign-in is needed in Stillfield.

1. Wear the chest strap to wake it. If you also have a watch, leave watch broadcasting off while pairing the strap. For a watch alone, enable **Broadcast Heart Rate**. For WHOOP, turn on **HR Broadcast** in the WHOOP app.
2. Before your first set, open **Tools → Connect heart rate**. Allow **Nearby devices**, then choose your sensor. Opening sensor setup during an active session ends that capture.
3. Wait for a live **bpm** reading and select **Back**. Use **Tools → Show tracker** if the heart rate is hidden. End the session to see the chart.

Stillfield tries to reconnect to the saved sensor each time it opens. If no reading appears, check that the sensor is awake and broadcasting, free up a Bluetooth connection if necessary, then choose **Heart rate → Find sensor** and select it again. **Forget sensor** clears the saved selection.

[Garmin lists the straps and watches that broadcast over Bluetooth](https://support.garmin.com/en-GB/?faq=Zj1947s6pqAHzBCAhLhrC9). Other brands can work if they advertise the standard service. ANT+ alone and devices that share data only through their own phone app are unsupported. We tested the Bluetooth message parser and discovery rules with simulated inputs. A physical Garmin pairing on Quest 2 still needs testing.

## What’s in this edition

Version 1.64 includes both fireside settings, stereo surf, procedural worlds, the Three Skies preview and local session history. The standalone download leaves out the optional cinema library. The [build guide](BUILD.md) explains the two optional flame effects used in the APK. It uses a native OpenXR renderer and a bundled local WebView for signal processing. No browser tabs, API keys or subscription are needed.

The app processes microphone input on the headset. It keeps session summaries and preferences locally and can store readings from a paired heart-rate sensor. The [Android manifest](direct/AndroidManifest.xml) requests no internet permission. Each installation starts with its own local data.

[Build and test from source](BUILD.md) · [Asset credits](ASSETS.md) · [Release files and checksums](https://github.com/0xmzz/stillfield/releases/tag/v1.64.0)
