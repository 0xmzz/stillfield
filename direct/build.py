"""Build Stillfield for development with your own Android debug key. See BUILD.md."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
SDK_ASSET = HERE / "sdk"
OPENXR_AAR = SDK_ASSET / "openxr.aar"
OPENXR_SHA256 = "9a731db8a21bfc5c4be47c8862a508a2e4db3d7167062dc65683cedf7563f0cd"
MODULES = (
    "reset-journal", "live-breath-world", "breath-input", "breath-rounds",
    "breath-phases", "live-breath", "breath-check",
    "breath-check-session", "live-check",
)


def fail(message: str) -> None:
    raise RuntimeError(message)


def required_directory(label: str, value: str | None, fallback: Path | None = None) -> Path:
    path = Path(value) if value else fallback
    if path is None or not path.is_dir():
        fail(f"{label} was not found at {path if path else 'not set'}. Set its environment variable.")
    return path


def required_file(label: str, path: Path) -> Path:
    if not path.is_file():
        fail(f"{label} was not found at {path}. Install the required tool or set its environment variable.")
    return path


def tools() -> tuple[Path, Path, Path, Path, Path]:
    java_home = required_directory("JAVA_HOME", os.environ.get("JAVA_HOME"))
    sdk_root = required_directory(
        "ANDROID_SDK_ROOT or ANDROID_HOME",
        os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME"),
    )
    build_tools = required_directory(
        "Android build-tools", os.environ.get("ANDROID_BUILD_TOOLS"),
        sdk_root / "build-tools" / "34.0.0",
    )
    android_jar = required_file("Android platform android-34",
                                sdk_root / "platforms" / "android-34" / "android.jar")
    ndk = required_directory("ANDROID_NDK_HOME", os.environ.get("ANDROID_NDK_HOME"),
                             sdk_root / "ndk" / "27.2.12479018")
    cxx = required_file(
        "Android NDK clang++",
        ndk / "toolchains" / "llvm" / "prebuilt" / "windows-x86_64" / "bin" / "clang++.exe",
    )
    for label, path in (
        ("javac", java_home / "bin" / "javac.exe"),
        ("d8", build_tools / "d8.bat"),
        ("aapt2", build_tools / "aapt2.exe"),
        ("zipalign", build_tools / "zipalign.exe"),
        ("apksigner", build_tools / "apksigner.bat"),
    ):
        required_file(label, path)
    return java_home, sdk_root, build_tools, android_jar, cxx


def run(*items: Path | str, cwd: Path = HERE) -> None:
    subprocess.run([str(x) for x in items], check=True, cwd=cwd)


def page() -> bytes:
    scripts = [(ROOT / "public" / (name + ".js")).read_text(encoding="utf-8") for name in MODULES]
    scripts.extend((HERE / name).read_text(encoding="utf-8")
                   for name in ("waves.js", "pulse.js", "pace.js", "corrections.js",
                                "reports.js", "fire.js", "engine.js"))
    if any("</script" in source.lower() for source in scripts):
        fail("A bundled script contains a closing script tag.")
    html = (
        "<!doctype html><meta charset=\"utf-8\"><meta name=\"viewport\" "
        "content=\"width=device-width\">"
        "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
        "script-src 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; "
        "form-action 'none'\"><body style=\"margin:0;background:#061322\">"
        "<script>window.onerror=function(m,f,n){Direct.status('error',"
        "'Audio engine error at line '+n);};</script>"
        + "".join("<script>\n" + source + "\n</script>" for source in scripts)
        + "</body>"
    )
    return html.encode("utf-8")


def build() -> None:
    if not OPENXR_AAR.is_file():
        fail(f"Bundled OpenXR AAR is missing at {OPENXR_AAR}.")
    if hashlib.sha256(OPENXR_AAR.read_bytes()).hexdigest() != OPENXR_SHA256:
        fail("The bundled OpenXR AAR checksum differs from the reviewed dependency.")
    java_home, sdk_root, build_tools, android_jar, cxx = tools()
    keystore = Path(os.environ.get("ANDROID_KEYSTORE",
                                    Path.home() / ".android" / "debug.keystore"))
    required_file("Android debug keystore", keystore)
    required_file("Campfire lake backdrop", ROOT / "public/assets/nightfall-alps.png")

    os.environ["JAVA_HOME"] = str(java_home)
    os.environ["PATH"] = str(java_home / "bin") + os.pathsep + os.environ.get("PATH", "")
    with tempfile.TemporaryDirectory(prefix="stillfield-direct-", dir=HERE) as name:
        tmp = Path(name)
        classes, dex, assets = tmp / "classes", tmp / "dex", tmp / "assets"
        classes.mkdir(); dex.mkdir(); assets.mkdir()

        # Extract only the reviewed headers and arm64 loader from the bundled AAR.
        include = tmp / "include"; include.mkdir()
        with zipfile.ZipFile(OPENXR_AAR) as archive:
            for entry in archive.namelist():
                if entry.startswith("prefab/modules/headers/include/") and not entry.endswith("/"):
                    relative = Path(entry).relative_to("prefab/modules/headers/include")
                    if relative.name:
                        target = include / relative
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(archive.read(entry))
                elif entry == "jni/arm64-v8a/libopenxr_loader.so":
                    (tmp / "libopenxr_loader.so").write_bytes(archive.read(entry))
        loader = required_file("OpenXR arm64 loader", tmp / "libopenxr_loader.so")

        # Direct Android build. This pinned AAR has no dependencies, resources,
        # extra permissions or manifest components. Do not bundle the x86 or 32-bit libraries.
        sdk = required_file("Meta Platform SDK 77.0.1", Path(os.environ["STILLFIELD_PLATFORM_AAR"]))
        if hashlib.sha256(sdk.read_bytes()).hexdigest() != "3d64b23d4cdfcc88a38758a7b403c5784eacc208b5ab6296e814e77dfa3fc9d3":
            fail("Meta Android Platform SDK checksum mismatch.")
        platform_jar = tmp / "platform.jar"
        platform_native = ("libovrplatformloader.so", "libpsdk_jni.so")
        with zipfile.ZipFile(sdk) as archive:
            platform_jar.write_bytes(archive.read("classes.jar"))
            (assets / "Meta-Platform-SDK-LICENSE.txt").write_bytes(archive.read("LICENSE"))
            for name in platform_native:
                (tmp / name).write_bytes(archive.read("jni/arm64-v8a/" + name))

        (assets / "engine.html").write_bytes(page())
        shutil.copyfile(ROOT / "public/assets/nightfall-alps.png", assets / "lake.png")
        for name in ("fire1.pcm", "fire2.pcm", "surf154.pcm", "fire-sources.txt",
                     "surf154-sources.txt", "sky152-sources.txt", "pit144-sources.txt",
                     "wood147-sources.txt", "wood149-sources.txt", "split147-sources.txt",
                     "flame147-sources.txt", "plume148-sources.txt", "camp-motion-sources.txt",
                     "coast156-sources.txt"):
            source = required_file(name, HERE / name)
            if name.endswith(".pcm") and (source.stat().st_size % 4 or source.stat().st_size < 96000 * 8):
                fail(f"Invalid campfire audio {source}.")
            shutil.copyfile(source, assets / name)
        shutil.copyfile(SDK_ASSET / "LICENSE", assets / "OpenXR-LICENSE.txt")

        shutil.copyfile(ROOT / "ASSETS.md", assets / "ASSETS.md")
        shutil.copyfile(ROOT / "LICENSE", assets / "Stillfield-LICENSE.txt")
        sources = sorted(HERE.glob("*.java"))
        if any(src.stem == "ReviewProvider" for src in sources):
            fail("Private diagnostic export must not ship.")
        run(java_home / "bin" / "javac.exe", "-encoding", "UTF-8", "-source", "8",
            "-target", "8", "-classpath", os.pathsep.join(map(str, (android_jar,platform_jar))), "-d", classes, *sources)
        run(build_tools / "d8.bat", "--min-api", "29", "--lib", android_jar,
            "--output", dex, platform_jar, *classes.rglob("*.class"))
        # Public distribution always uses the built-in fire path.
        flags = []
        optional = {"camp-motion.bin": "SF_NO_MOTION", "plume148.bin": "SF_NO_PLUME"}
        local_fire = HERE
        for line in (HERE / "assets.sha256").read_text(encoding="ascii").splitlines():
            expected, name = line.split()
            source = (local_fire if name in optional else HERE) / name
            if name in optional:
                flags.append("-D" + optional[name])
                print("Alternate fire path without", name, flush=True)
                continue
            with source.open("rb") as f:
                if hashlib.file_digest(f, "sha256").hexdigest() != expected:
                    fail(f"Asset checksum mismatch for {name}.")
        basis = hashlib.sha256()
        for mesh in ("pit144.bin", "wood149.bin"):
            basis.update((HERE / mesh).read_bytes())
        basis.update((HERE / "hearth_basis.h").read_bytes().replace(b"\r\n", b"\n"))
        if basis.hexdigest() != "0d085b96d2ec63019570930c6957fdd9509652c00a62120541fcab56574124c9":
            fail("Hearth geometry or basis changed. Verify light150.bin before packaging.")
        ndk = cxx.parents[5]
        glslc = required_file("Vulkan shader compiler", ndk / "shader-tools/windows-x86_64/glslc.exe")
        run(glslc, "--target-env=vulkan1.2", "-O", "-mfmt=c",
            "hearth_query.comp", "-o", tmp / "hearth_query.inc")
        print("Verified runtime assets and compiled the light query", flush=True)
        run(cxx, "--target=aarch64-linux-android29", "-std=c++17", "-static-libstdc++",
            "-fPIC", "-shared", "-O3", "-Wall", "-Wextra",
            "-Wno-missing-field-initializers", "-fvisibility=hidden", "-Wl,-z,defs",
            "-Wl,-z,max-page-size=16384", "-Wl,-soname,libstillfield.so",
            "-Wl,--build-id=sha1", "-Wl,--strip-all", "-DSTILLFIELD_FILMS=0",
            *flags, "-I", include, "-I", tmp, "hearth_query.cpp", "bridge.cpp", "xr.cpp", "scene.cpp", "fire_tiles.S",
            "film.cpp", "-L", tmp, "-lopenxr_loader", "-landroid", "-llog",
            "-lvulkan", "-lEGL", "-lGLESv3", "-ljnigraphics", "-lmediandk",
            "-o", tmp / "libstillfield.so")
        run(build_tools / "aapt2.exe", "compile", "--dir", ROOT / "android/res",
            "-o", tmp / "res.zip")
        unsigned = tmp / "unsigned.apk"
        run(build_tools / "aapt2.exe", "link", "--auto-add-overlay", "--manifest",
            HERE / "AndroidManifest.xml", "--min-sdk-version", "29",
            "--target-sdk-version", "34", "-I", android_jar, "-R", tmp / "res.zip",
            "-A", assets, "-o", unsigned)
        with zipfile.ZipFile(unsigned, "a", compression=zipfile.ZIP_DEFLATED) as archive:
            for dex_file in dex.glob("*.dex"):
                archive.write(dex_file, dex_file.name)
            archive.write(tmp / "libstillfield.so", "lib/arm64-v8a/libstillfield.so")
            archive.write(loader, "lib/arm64-v8a/libopenxr_loader.so")
            for name in platform_native:
                archive.write(tmp / name, "lib/arm64-v8a/" + name)
        aligned, signed = tmp / "aligned.apk", tmp / "app.apk"
        run(build_tools / "zipalign.exe", "-f", "4", unsigned, aligned)
        run(build_tools / "apksigner.bat", "sign", "--ks", keystore,
            "--ks-pass", "pass:android", "--key-pass", "pass:android",
            "--ks-key-alias", "androiddebugkey", "--out", signed, aligned)
        run(build_tools / "apksigner.bat", "verify", "--verbose", signed)
        with zipfile.ZipFile(signed) as package:
            paths = set(package.namelist())
            if any(name.lower().endswith((".mp4", ".webm", ".keystore", ".jks", ".pem", ".p12", ".dpapi"))
                   for name in paths):
                fail("Unexpected movie or private signing material in the public build.")
            if not {"assets/surf154.pcm", "assets/engine.html", "lib/arm64-v8a/libstillfield.so"} <= paths:
                fail("The public package is incomplete.")
        output = ROOT / "dist/Stillfield-dev.apk"
        output.parent.mkdir(exist_ok=True)
        shutil.copyfile(signed, output)
        print(f"{output} {hashlib.sha256(output.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    build()
