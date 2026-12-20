#!/usr/bin/env python3
"""Build the Android app (docs/android.md): build/android/Aura.apk, for 64-bit ARM phones.

Needs tools/fetch_android.sh's tools, and slangc on the PATH. No Gradle: the SDK's own tools do it."""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = Path(os.environ.get("ANDROID_TOOLS", Path.home() / "tools/android"))
SDL_JAVA = ROOT / "third_party/SDL/android-project/app/src/main/java"
API = 29  # the oldest Android: 10
PASSWORD = "android"  # the debug key's, as Android Studio's own: it protects nothing


def run(*command, **options):
    subprocess.run([str(c) for c in command], check=True, **options)


def output(*command):
    return subprocess.run([str(c) for c in command], check=True, capture_output=True, text=True).stdout.strip()


def icon(path):
    sys.path.insert(0, str(ROOT / "tools"))
    import make_aura_icon
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(make_aura_icon.png(192, make_aura_icon.draw(192)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/android")
    parser.add_argument("--no-compile", action="store_true", help="package the library as it is")
    args = parser.parse_args()
    if not (TOOLS / "ndk").is_dir():
        sys.exit(f"no Android tools in {TOOLS}: run tools/fetch_android.sh")
    build = args.build_dir.resolve()
    env = dict(os.environ, JAVA_HOME=str(TOOLS / "jdk"), PATH=f"{TOOLS / 'jdk/bin'}:{os.environ['PATH']}")

    if not args.no_compile:
        run("cmake", "-S", ROOT, "-B", build / "native", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_TOOLCHAIN_FILE={TOOLS / 'ndk/build/cmake/android.toolchain.cmake'}",
            "-DANDROID_ABI=arm64-v8a", f"-DANDROID_PLATFORM=android-{API}", "-DANDROID_STL=c++_static",
            "-DIMOQ_BUILD_GAME=ON")
        run("cmake", "--build", build / "native", "--target", "imoq")

    stage = build / "stage"
    shutil.rmtree(stage, ignore_errors=True)
    libs = stage / "apk/lib/arm64-v8a"
    libs.mkdir(parents=True)
    strip = TOOLS / "ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
    for library in build.glob("native/lib*.so"):
        run(strip, "--strip-unneeded", library, "-o", libs / library.name)

    assets = stage / "assets"
    assets.mkdir()
    commit = output("git", "-C", ROOT, "rev-parse", "--short=8", "HEAD")
    (assets / "version.txt").write_text(commit + "\n")

    res = stage / "res"
    shutil.copytree(ROOT / "port/android/res", res)
    icon(res / "mipmap-xxxhdpi/ic_launcher.png")
    tools, jar = TOOLS / "build-tools", TOOLS / "platform/android.jar"
    run(tools / "aapt2", "compile", "--dir", res, "-o", stage / "res.zip")
    run(tools / "aapt2", "link", "-I", jar, "--manifest", ROOT / "port/android/AndroidManifest.xml", "-A", assets,
        "--version-code", output("git", "-C", ROOT, "rev-list", "--count", "HEAD"), "--version-name", commit,
        "--debug-mode", "-o", stage / "app.apk", stage / "res.zip")

    classes = stage / "classes"
    sources = [*SDL_JAVA.rglob("*.java"), *(ROOT / "port/android/java").rglob("*.java")]
    run("javac", "-nowarn", "-Xlint:-options", "-source", "8", "-target", "8", "-encoding", "utf-8",
        "-bootclasspath", jar, "-d", classes, *sources, env=env)
    run(tools / "d8", "--release", "--min-api", API, "--lib", jar, "--output", stage / "apk",
        *classes.rglob("*.class"), env=env)
    run("jar", "uf", stage / "app.apk", "-C", stage / "apk", ".", env=env)

    key = TOOLS / "debug.keystore"
    if not key.exists():
        run("keytool", "-genkeypair", "-keystore", key, "-storepass", PASSWORD, "-alias", "debug", "-keyalg", "RSA",
            "-keysize", "2048", "-validity", "10000", "-dname", "CN=Android Debug", env=env)
    run(tools / "zipalign", "-f", "-P", "16", "4", stage / "app.apk", stage / "aligned.apk")
    apk = build / "Aura.apk"
    run(tools / "apksigner", "sign", "--ks", key, "--ks-pass", f"pass:{PASSWORD}", "--out", apk, stage / "aligned.apk", env=env)
    print(f"{apk} ({apk.stat().st_size // 1024} KiB)")


if __name__ == "__main__":
    main()
