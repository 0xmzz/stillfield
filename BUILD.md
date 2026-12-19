# Building Stillfield Direct

For installation only, use the [prebuilt APK](https://github.com/0xmzz/stillfield/releases/tag/v1.39.1). It contains the fire, procedural worlds, the Three Skies score and the local breath engine. The public build does not package or stream any films.

## Windows build

Use Python 3.11 or later, JDK 17, Android SDK Platform 34, Build Tools 34.0.0 and NDK r27c (27.2.12479018). The build uses the Windows toolchain directly. The OpenXR loader, headers, textures and fire recordings are included.

Set `JAVA_HOME` to the JDK root and `ANDROID_SDK_ROOT` or `ANDROID_HOME` to the Android SDK root. Set `ANDROID_NDK_HOME` if your NDK lives outside the SDK’s `ndk/27.2.12479018` directory.

The build signs with the conventional Android debug keystore at `$HOME/.android/debug.keystore`. If this file does not exist, Android Studio can generate one when you build a debug app. Alternatively run the following in PowerShell with a JDK installed. This creates a development key only if the file is absent.

```powershell
$key = Join-Path $HOME '.android/debug.keystore'
if (-not (Test-Path -LiteralPath $key)) {
    New-Item -ItemType Directory -Force (Split-Path $key) | Out-Null
    & "$env:JAVA_HOME/bin/keytool.exe" -genkeypair -keystore $key -storepass android -alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
}
```

From the repository root, run

```powershell
python -B direct/build.py
```

The script checks the bundled OpenXR archive, compiles Java and ARM64 C++, packages the local web engine, signs the APK and verifies its signature. The output is `dist/Stillfield-Direct.apk`. Keep your keystore private. Android requires the same signing key for in-place updates. A personal build with a different key cannot update the downloadable APK. Removing an existing installation also removes its local session data.

## Local checks and preview

With Node.js 22 or later, run

```sh
node --test direct/*.test.cjs tests/*.test.cjs
node direct/camp-preview.cjs
```

Open `dist/Stillfield-Campfire.html` in a WebGL 2 browser. Hold Space to send a puff and release it to let the fire catch. Drag across the scene to aim. The offline preview has simulated input and no headset, microphone or audio requirements.

For native checks, use a C++17 compiler and JDK 17. Run the following in PowerShell with those tools on the path.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++17 direct/checks/RenderProfileCheck.cpp -o build/profile.exe
.\build\profile.exe
g++ -std=c++17 direct/checks/AirColumnCheck.cpp -o build/air.exe
.\build\air.exe
javac -encoding UTF-8 -d build direct/Afterglow.java direct/checks/AfterglowTimelineCheck.java direct/WaveMixer.java direct/checks/FireSoundCheck.java
java -ea -cp build dev.stillfield.direct.AfterglowTimelineCheck
java -ea -cp build dev.stillfield.direct.FireSoundCheck build/fire.wav direct/fire1.pcm direct/fire2.pcm
```

## Rendering and device checks

The full profile shares a 112 × 112 × 80 simulation across both eyes. The compact profile caps the eye buffers at 1216 × 1344, uses an 80 × 80 × 56 grid and takes 14 samples along each viewing ray. Both keep the runtime field of view. If the compute shader is unavailable the renderer evaluates the flame directly in the fragment shader.

The app logs the profile and eye size under `StillfieldXR`. To check a connected headset, run `adb -d logcat -s StillfieldXR` while launching. Check stereo tracking, the sound switch, a gentle puff, the return of the flame, the hand or controller menu and the session chart. Synthetic checks cannot determine a physical headset’s microphone sensitivity or sustained frame rate.
