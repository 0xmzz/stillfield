# Building Stillfield Direct

For installation only, use the [prebuilt APK](https://github.com/0xmzz/stillfield/releases/tag/v1.64.0). It contains the fire, procedural worlds, the Three Skies score and the local breath engine. The public build omits the personal film library. The checkout includes the offline assets needed to build Campfire.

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

## Optional flame effects

A plain checkout builds with the simulated flame and the CC BY-SA split-flame atlas. The release APK also integrates two separately prepared inputs. Neither raw recordings nor these optional packed files are in the repository. The build never downloads them.

To reproduce the extra layers, obtain the source files separately under their [respective terms](ASSETS.md). The preparation scripts use Python, NumPy, SciPy, OpenCV and FFmpeg. Use the 200-frame VDB archive described in [the motion notes](direct/camp-motion-sources.txt) and the 1080 × 1920 recording linked in [the plume notes](direct/plume148-sources.txt).

```powershell
python -B direct/pack_camp_volume.py path/to/campfire.zip
python -B direct/prepare_plume148.py path/to/8710513-hd_1080_1920_30fps.mp4
python -B direct/build.py
```

The scripts write `camp-motion.bin` and `plume148.bin` to `direct/`. Set `STILLFIELD_FIRE_ASSETS` to another directory if you already prepared those files elsewhere. The build uses each optional file only if present and checks it against [the asset manifest](direct/assets.sha256). A mismatch stops the build. Do not commit the optional inputs or outputs.

## Local checks and preview

With Node.js 22 or later, run

```sh
node --test direct/*.test.cjs tests/*.test.cjs
node direct/camp-preview.cjs
```

The optional desktop harness preserves the earlier 1.39 fire shader for input experiments. To see the current native scene use the [Ember Tide recording](docs/Ember-Tide.mp4). Open `dist/Stillfield-Campfire.html` in a WebGL 2 browser. Hold Space to send a puff and release it to let the fire catch. Drag across the scene to aim. The offline preview has simulated input and no headset, microphone or audio requirements.

For native checks, use a C++17 compiler and JDK 17. Run the following in PowerShell with those tools on the path.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++17 direct/checks/RenderProfileCheck.cpp -o build/profile.exe
.\build\profile.exe
g++ -std=c++17 direct/checks/AirColumnCheck.cpp -o build/air.exe
.\build\air.exe
javac -encoding UTF-8 -d build direct/Afterglow.java direct/checks/AfterglowTimelineCheck.java direct/WaveMixer.java direct/checks/FireSoundCheck.java direct/checks/SurfCheck.java
java -ea -cp build dev.stillfield.direct.AfterglowTimelineCheck
javac -encoding UTF-8 -d build direct/HeartProtocol.java direct/checks/HeartCheck.java
java -ea -cp build dev.stillfield.direct.HeartCheck
java -ea -cp build dev.stillfield.direct.FireSoundCheck build/fire.pcm direct/fire1.pcm direct/fire2.pcm
java -ea -cp build dev.stillfield.direct.SurfCheck direct/surf154.pcm build/mix.pcm
node direct/checks/leakage.cjs build/mix.pcm
```

## Rendering and device checks

The full profile shares a 72 × 84 × 52 flame simulation across the eyes. It starts at the runtime’s recommended size up to 1680 × 1760. Quest 2 and unrecognized GPUs use the compact path. It caps the eye buffers at 1216 × 1344, uses a 64 × 72 × 48 grid and renders the ocean at three quarters of the active eye dimensions, capped at 912 × 1008. It uses 152 angular water samples, 2,400 drops and 1,800 spray points. Both profiles scale their viewports down under sustained load and recover detail when there is headroom. The projection stays fixed. A fragment shader can render the flame if the compute shader is unavailable.

The app logs its profile and eye size under `StillfieldXR`. To check a connected headset, run `adb -d logcat -s StillfieldXR` while launching. Check stereo tracking, the sound switch, a gentle puff, the return of the flame, the hand or controller menu and the session chart. Use **Tools → Worlds** to change the scenery mid-set, then reopen the app to check the saved selection.

## Ember Tide checks

Run `python -B -m pytest -q direct/checks` with NumPy, SciPy, pytest and the dependencies imported by the asset generators. The native checks in `direct/checks` include `RenderProfileCheck.cpp`, `Clarity160.cpp`, `ControlCursor.cpp`, `Burn158.cpp` and `TideBlend.cpp`. Compile each with a C++17 compiler. The audio check `CampPhaseSoundCheck.java` runs alongside `WaveMixer.java`.

We used a Quest 3 GPU to check both profiles offscreen. With a 1216 × 1336 eye target the compact path rendered the moving water, sky, fire, rain and cliff meshes. We also exercised a reduced viewport and switches in both directions. These tests do not establish frame rate, microphone behavior or comfort on a physical Quest 2.

## Optional asset generation

The checkout already includes the packed coast, sky and aurora. To rebuild the original procedural terrain and curtain data, run `python -B direct/make_tide164.py`. The [sky notes](direct/sky152-sources.txt) identify the source EXR and panorama used by `make_stars161.py` and `make_sky152.py`.

To prepare new coast bakes, place the 2K glTF, buffer and JPG maps from the [four coastal scans](direct/coast156-sources.txt) in `prototypes/coast156`. Each scan uses `<id>_2k.gltf`, `<id>.bin` and `<id>_{diff,nor_gl,arm}_2k.jpg`. Use the original glTF layout. With Node, meshoptimizer, FFmpeg, NumPy and SciPy installed, run `node reduce.cjs`, `python -B layout.py` and `node maps.cjs` there. From the repository root run `python -B direct/make_reef156.py` and `python -B direct/make_rock156.py` with the Python ASTC encoder installed. Source revisions and encoders can change the output. Compare the results with the shipped scene before updating any pinned hashes.
