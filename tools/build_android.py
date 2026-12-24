#!/usr/bin/env python3
"""Build the Android app (docs/android.md): build/android/Aura.apk, for 64-bit ARM phones.

Needs tools/fetch_android.sh's tools, and slangc on the PATH. No Gradle: the SDK's own tools do it.
--release makes the app that ships (tools/package.py android-arm64 does too): signed with the release key,
without the testing switches. --make-key makes that key, once for the app's whole life.
--bundle also makes Aura.aab, what Google Play takes: signed with the upload key (--make-upload-key)."""
import argparse
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = Path(os.environ.get("ANDROID_TOOLS", Path.home() / "tools/android"))
SDL_JAVA = ROOT / "third_party/SDL/android-project/app/src/main/java"
API = 29  # the oldest Android: 10
PASSWORD = "android"  # the debug key's, as Android Studio's own: it protects nothing
# The release key: Android installs an update only over an app signed with the same one. Not in the
# repository; its password is in the file beside it, KEY.password.
RELEASE_KEY = Path(os.environ.get("AURA_ANDROID_KEY", Path.home() / ".config/aura/android-release.keystore"))
# The upload key: it only tells Google Play that a bundle is ours; Play signs what players get. Kept as the
# release key is, but Google can replace a lost one.
UPLOAD_KEY = Path(os.environ.get("AURA_ANDROID_UPLOAD_KEY", Path.home() / ".config/aura/android-upload.keystore"))
UPLOAD_ALIAS = "aura-upload"


def run(*command, **options):
    subprocess.run([str(c) for c in command], check=True, **options)


def output(*command):
    return subprocess.run([str(c) for c in command], check=True, capture_output=True, text=True).stdout.strip()


def java():
    return dict(os.environ, JAVA_HOME=str(TOOLS / "jdk"), PATH=f"{TOOLS / 'jdk/bin'}:{os.environ['PATH']}")


def password_file(key):
    return key.with_name(key.name + ".password")


def new_key(key, alias, name):
    key.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    with open(os.open(password_file(key), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:
        f.write(secrets.token_urlsafe(32) + "\n")
    run("keytool", "-genkeypair", "-keystore", key, "-storepass:file", password_file(key), "-alias", alias,
        "-keyalg", "RSA", "-keysize", "4096", "-validity", "18250", "-dname", f"CN={name}", env=java())
    key.chmod(0o600)


def make_key():
    if RELEASE_KEY.exists() or password_file(RELEASE_KEY).exists():
        sys.exit(f"{RELEASE_KEY} is there already: a new key couldn't update the apps signed with it")
    new_key(RELEASE_KEY, "aura", "Aura")
    print(f"{RELEASE_KEY} and {password_file(RELEASE_KEY).name}: keep a copy of both somewhere safe and private.\n"
          "Without them no update can be installed over the app, and uninstalling it deletes its saves.")


def make_upload_key():
    if UPLOAD_KEY.exists() or password_file(UPLOAD_KEY).exists():
        sys.exit(f"{UPLOAD_KEY} is there already: Google Play takes bundles signed with that one only")
    new_key(UPLOAD_KEY, UPLOAD_ALIAS, "Aura upload")
    print(f"{UPLOAD_KEY} and {password_file(UPLOAD_KEY).name}: keep both private.")


def debug_key():
    key = TOOLS / "debug.keystore"
    if not key.exists():
        run("keytool", "-genkeypair", "-keystore", key, "-storepass", PASSWORD, "-alias", "debug", "-keyalg", "RSA",
            "-keysize", "2048", "-validity", "10000", "-dname", "CN=Android Debug", env=java())
    return key


def check_release_key():
    if not RELEASE_KEY.is_file() or not password_file(RELEASE_KEY).is_file():
        sys.exit(f"no release key ({RELEASE_KEY} and {password_file(RELEASE_KEY).name}): put it there, name it in "
                 "AURA_ANDROID_KEY, or make the app's first one with tools/build_android.py --make-key")


def check_upload_key():
    if not UPLOAD_KEY.is_file() or not password_file(UPLOAD_KEY).is_file():
        sys.exit(f"no upload key ({UPLOAD_KEY} and {password_file(UPLOAD_KEY).name}): put it there, name it in "
                 "AURA_ANDROID_UPLOAD_KEY, or make one with tools/build_android.py --make-upload-key")


def version_name(commit):
    """What players see: 1.2.3 at the tag v1.2.3, 1.2.3-4-gabcdef12 four commits later; the commit before any such tag."""
    dirty = "-dirty" if "-dirty" in commit else ""
    found = subprocess.run(["git", "-C", str(ROOT), "describe", "--tags", "--match", "v[0-9]*", "--abbrev=8", commit.split("-")[0]],
                           capture_output=True, text=True)
    return (found.stdout.strip()[1:] if found.returncode == 0 else commit[:8]) + dirty


def sign(aligned, apk, release, over_debug):
    signer = TOOLS / "build-tools/apksigner"
    debug = ["--ks", debug_key(), "--ks-pass", f"pass:{PASSWORD}"]
    ours = ["--ks", RELEASE_KEY, "--ks-pass", f"file:{password_file(RELEASE_KEY)}"]
    if over_debug:
        # Android's key change: this package says the debug key handed over to the release key, so it installs over
        # a debug build and keeps its saves. The debug key gets nothing by it: no update, no data.
        lineage = aligned.with_name("lineage")
        lineage.unlink(missing_ok=True)
        none = [f"--set-{what}" for what in ("shared-uid", "permission", "rollback", "auth")]
        capabilities = ["--set-installed-data", "true", *(x for what in none for x in (what, "false"))]
        run(signer, "rotate", "--out", lineage, "--old-signer", *debug, *capabilities, "--new-signer", *ours, env=java())
        run(signer, "sign", "--v4-signing-enabled", "false", *debug, "--next-signer", *ours, "--lineage", lineage, "--rotation-min-sdk-version", API,
            "--out", apk, aligned, env=java())
    else:
        run(signer, "sign", "--v4-signing-enabled", "false", *(ours if release else debug), "--out", apk, aligned, env=java())
    run(signer, "verify", apk, env=java())


def icon(path):
    sys.path.insert(0, str(ROOT / "tools"))
    import make_aura_icon
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(make_aura_icon.png(192, make_aura_icon.draw(192)))


def make_bundle(build, stage, linked, release):
    """The app as Google Play takes it, build/Aura.aab: `linked` is aapt2's output in the protobuf format, the
    dex files and libraries are in stage/apk. Play makes the APK players get from it."""
    module = stage / "base.zip"
    with zipfile.ZipFile(linked) as source, zipfile.ZipFile(module, "w", zipfile.ZIP_DEFLATED) as out:
        for name in source.namelist():
            out.writestr("manifest/" + name if name == "AndroidManifest.xml" else name, source.read(name))
        for path in sorted((stage / "apk").rglob("*")):
            if path.is_file():
                name = path.relative_to(stage / "apk").as_posix()
                out.write(path, "dex/" + name if name.endswith(".dex") else name)
        out.writestr("assets/store.txt", "Google Play\n") # (updates are Play's: the app sends no one to a package elsewhere)
    # One kind of phone, one icon size: nothing to split, so players get the APK we ship elsewhere. Its libraries
    # are unpacked at installation, as the manifest's extractNativeLibs says.
    config = stage / "BundleConfig.json"
    config.write_text(json.dumps({"optimizations": {
        "splitsConfig": {"splitDimension": [{"value": v, "negate": True} for v in ("ABI", "SCREEN_DENSITY", "LANGUAGE")]},
        "uncompressNativeLibraries": {"enabled": False}}}))
    # The function names, for Play's crash reports; the library with all its symbols stays with us.
    symbols = []
    (stage / "symbols").mkdir()
    for library in build.glob("native/lib*.so"):
        table = stage / "symbols" / (library.name + ".sym")
        run(TOOLS / "ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip", "--strip-debug", library, "-o", table)
        symbols += [f"--metadata-file=com.android.tools.build.debugsymbols/arm64-v8a/{table.name}:{table}"]
    unsigned = stage / "unsigned.aab"
    bundletool = ["java", "-jar", TOOLS / "bundletool/bundletool.jar"]
    run(*bundletool, "build-bundle", f"--modules={module}", f"--config={config}", f"--output={unsigned}", *symbols, env=java())
    run(*bundletool, "validate", f"--bundle={unsigned}", env=java(), stdout=subprocess.DEVNULL)
    key = (["-keystore", UPLOAD_KEY, "-storepass:file", password_file(UPLOAD_KEY)] if release else
           ["-keystore", debug_key(), "-storepass", PASSWORD])
    bundle = build / "Aura.aab"
    run("jarsigner", *key, "-sigalg", "SHA256withRSA", "-digestalg", "SHA-256", "-signedjar", bundle, unsigned,
        UPLOAD_ALIAS if release else "debug", env=java(), stdout=subprocess.DEVNULL)
    # (jarsigner says "jar verified." or not, and returns 0 for both)
    said = subprocess.run(["jarsigner", "-verify", str(bundle)], env=java(), capture_output=True, text=True).stdout
    if not re.search(r"^jar verified", said, re.M):
        sys.exit(f"{bundle} isn't signed as it should be:\n{said}")
    return bundle


def compile_library(build, release=False):
    run("cmake", "-S", ROOT, "-B", build / "native", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_TOOLCHAIN_FILE={TOOLS / 'ndk/build/cmake/android.toolchain.cmake'}",
        "-DANDROID_ABI=arm64-v8a", f"-DANDROID_PLATFORM=android-{API}", "-DANDROID_STL=c++_static",
        "-DIMOQ_BUILD_GAME=ON", f"-DIMOQ_TEST_SWITCHES={'OFF' if release else 'ON'}")
    run("cmake", "--build", build / "native", "--target", "imoq")


def build_app(build, *, release=False, compile=True, over_debug=False, bundle=False, licenses=None, commit=None):
    """Build the app in `build`; `licenses`: a folder of notices to put in it; `commit`: its version; `bundle`: make
    Aura.aab beside the APK too. Returns the APK."""
    if not (TOOLS / "ndk").is_dir() or (bundle and not (TOOLS / "bundletool").is_dir()):
        sys.exit(f"Android tools missing in {TOOLS}: run tools/fetch_android.sh")
    if release or over_debug:
        check_release_key()
    if release and bundle:
        check_upload_key()
    build = build.resolve()
    if compile:
        compile_library(build, release)

    stage = build / "stage"
    shutil.rmtree(stage, ignore_errors=True)
    libs = stage / "apk/lib/arm64-v8a"
    libs.mkdir(parents=True)
    strip = TOOLS / "ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
    for library in build.glob("native/lib*.so"):
        run(strip, "--strip-unneeded", library, "-o", libs / library.name)

    assets = stage / "assets"
    assets.mkdir()
    if not commit:
        commit = output("git", "-C", ROOT, "rev-parse", "HEAD")
        if output("git", "-C", ROOT, "status", "--porcelain", "--untracked-files=no", "--ignore-submodules"):
            commit += "-dirty"
    built = int(output("git", "-C", ROOT, "log", "-1", "--format=%ct"))
    (assets / "version.txt").write_text(commit + "\n")
    (assets / "built.txt").write_text(f"{built}\n")
    if licenses:
        shutil.copytree(licenses, assets / "licenses")

    res = stage / "res"
    shutil.copytree(ROOT / "port/android/res", res)
    icon(res / "mipmap-xxxhdpi/ic_launcher.png")
    tools, jar = TOOLS / "build-tools", TOOLS / "platform/android.jar"
    run(tools / "aapt2", "compile", "--dir", res, "-o", stage / "res.zip")
    # (the version code: the commit's time in minutes, as Android installs no lower one over a higher)
    link = [tools / "aapt2", "link", "-I", jar, "--manifest", ROOT / "port/android/AndroidManifest.xml", "-A", assets,
            "--version-code", built // 60, "--version-name", version_name(commit), *([] if release else ["--debug-mode"])]
    run(*link, "-o", stage / "app.apk", stage / "res.zip")

    classes = stage / "classes"
    sources = [*SDL_JAVA.rglob("*.java"), *(ROOT / "port/android/java").rglob("*.java")]
    run("javac", "-nowarn", "-Xlint:-options", "-source", "8", "-target", "8", "-encoding", "utf-8",
        "-bootclasspath", jar, "-d", classes, *sources, env=java())
    run(tools / "d8", "--release", "--min-api", API, "--lib", jar, "--output", stage / "apk",
        *classes.rglob("*.class"), env=java())
    run("jar", "uf", stage / "app.apk", "-C", stage / "apk", ".", env=java())

    run(tools / "zipalign", "-f", "-P", "16", "4", stage / "app.apk", stage / "aligned.apk")
    apk = build / "Aura.apk"
    sign(stage / "aligned.apk", apk, release, over_debug)
    (build / "Aura.aab").unlink(missing_ok=True) # (an earlier build's)
    if bundle:
        run(*link, "--proto-format", "-o", stage / "proto.apk", stage / "res.zip")
        make_bundle(build, stage, stage / "proto.apk", release)
    return apk


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, help="default: build/android, or build/android-release")
    parser.add_argument("--no-compile", action="store_true", help="package the library as it is")
    parser.add_argument("--release", action="store_true", help="the app that ships")
    parser.add_argument("--over-debug", action="store_true",
                        help="with --release: a package that also installs over a debug build of this computer, once")
    parser.add_argument("--bundle", action="store_true", help="make Aura.aab too, for Google Play")
    parser.add_argument("--compile-only", action="store_true", help="the library, not packaged: needs no key")
    parser.add_argument("--make-key", action="store_true", help="make the release key")
    parser.add_argument("--make-upload-key", action="store_true", help="make the key for uploads to Google Play")
    args = parser.parse_args()
    if args.make_key:
        return make_key()
    if args.make_upload_key:
        return make_upload_key()
    if args.compile_only and args.no_compile:
        parser.error("--compile-only and --no-compile leave nothing to do")
    if args.over_debug and not args.release:
        parser.error("--over-debug goes with --release")
    build = args.build_dir or ROOT / "build" / ("android-release" if args.release else "android")
    if args.compile_only:
        return compile_library(build.resolve(), args.release)
    apk = build_app(build, release=args.release, compile=not args.no_compile, over_debug=args.over_debug, bundle=args.bundle)
    for made in [apk, *([apk.with_suffix(".aab")] if args.bundle else [])]:
        print(f"{made} ({made.stat().st_size // 1024} KiB)")


if __name__ == "__main__":
    main()
