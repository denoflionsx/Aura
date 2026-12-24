# Aura on Android

An early version: the same game as on a computer, as an app. It needs Android 10, a 64-bit ARM phone with
Vulkan 1.1. Play with the on-screen controls or a controller (Bluetooth or USB).

## Touch controls

- Left thumb: the stick appears where it lands. The D-pad is beside it, and takes its place in menus.
- Right thumb: the PS2 buttons. Drag anywhere else to turn the camera, pinch to zoom.
- With **PC Settings → Game → Auto-attack** on, an **AUTO** button turns the attacking on and off.
- In menus: tap a row to choose it, drag to scroll.
- The button at the top centre, or Android's Back, opens Aura's menu. Tap beside it to close it.
- Using a controller hides the controls; a touch brings them back.
- Typing: the phone's keyboard opens for a name or a window's text box. Put away, it comes back with a tap
  (in a window: on the box).

**Game → Controller** has their size and when they show. On a computer with a touch screen, set
**On-screen controls** to *After any touch*.

## Build

On Linux or WSL, with the tools of [Building Aura](building.md) and `slangc`:

```sh
bash tools/fetch_android.sh --accept-sdk-license
bash tools/build_ffmpeg.sh android
python3 tools/build_android.py
```

The first puts Google's NDK and build tools and a JDK in `~/tools/android` (`ANDROID_TOOLS` names another
folder); the option says you accept the [Android SDK License Agreement](https://developer.android.com/studio/terms).
The second is for the movies. The last makes `build/android/Aura.apk`, signed with a debug key it makes
for this computer. Another computer's build has another key: uninstall the app before installing that one, and
copy `memcard/` away first, since uninstalling deletes the app's folder. An older commit's build needs
`adb install -r -d`.

### The app that ships

```sh
python3 tools/build_android.py --make-key
python3 -I tools/package.py android-arm64
```

The first makes the release key, **once for the app's whole life**: Android installs an update only over an app
signed with the same key. It goes in `~/.config/aura/android-release.keystore`, its password in the file beside it
(`AURA_ANDROID_KEY` names another place). Keep a copy of both somewhere safe, and never in the repository: with
the key lost, players would have to uninstall the app, and lose their saves, to get another version.

The second makes `dist/Aura-VERSION-android-arm64.apk`: without the testing switches, and without `args` (below).
Its licenses are in the app and in `dist/licenses`, and the library with its symbols beside it.

GitHub signs the releases it builds ([building.md](building.md#releases-by-github) on `online`) with the same key, kept as two
secrets of the repository's `android-release` environment, which only `online` may use: `ANDROID_RELEASE_KEY` (the
keystore in base64) and `ANDROID_RELEASE_KEY_PASSWORD`. Give the environment a required reviewer, or anyone who can push to
`online` can sign with it. GitHub never shows a secret again: it is no copy of the key.

A debug build's key is another one. To move a phone from a debug build of this computer to the release and keep its
saves, install this once; releases install over it:

```sh
python3 tools/build_android.py --release --over-debug
adb install -r build/android-release/Aura.apk
```

## Install

Turn on USB debugging in the phone's developer options, then:

```sh
adb install -r build/android/Aura.apk
```

Choose the four disc images from one region (US, PAL, JP or KR) in Android's file picker.
Select them together or one by one from the phone or a USB drive. Allow 7.5 GB of free space
in addition to the images. Keep Aura open during setup. Afterward you can remove the images.

Under **PC Settings → Game**, choose **Language** to switch languages or
**Language discs** to import another region's text and artwork on the next start.
You can also switch languages from **☰ → Game → Language**.

With less space, or a computer's Aura already set up, copy its `base.zip` instead. Start the app
once first, so Android makes its folder:

```sh
adb push base.zip /sdcard/Android/data/online.dothack.aura/files/
```

That folder is the game's, as the executable's is on a computer: `imoq.ini`, `memcard/`, `mods/`,
`imoq.log` and the logs before it.

Mods: download a mod's `.zip` on the phone, then ☰, Game, Mods, **Add a mod...**. **Remove...** deletes one at
the next start. From a computer, they go in `mods/` by USB or `adb push` (`.zip` files or folders). The app makes that folder at its first start; don't make it yourself, or the app can't write in it.

## Test

```sh
adb shell am start -S -n online.dothack.aura/.AuraActivity -e args "'env:IMOQ_PERF_LOG=1'"
adb pull /sdcard/Android/data/online.dothack.aura/files/imoq.log
adb logcat -d -s Aura SDL libc DEBUG
```

`args` takes the game's options, and `env:NAME=VALUE` for the environment's. A crash report names
`libmain.so(+0x...)`: give that offset to the NDK's
`llvm-symbolizer --obj=build/android/native/libmain.so`.

Without a phone, the game's code runs on Android's C library under `qemu-aarch64`, with no window:
configure with the NDK's toolchain file, `-DIMOQ_HOST=headless -DIMOQ_FFMPEG=OFF -DCMAKE_EXE_LINKER_FLAGS=-static`.
`adb shell` runs the same program on a phone.

## How it differs

- The game is a library, `libmain.so`, with SDL in it; SDL's own Java activity starts it
  (`port/android`).
- Android's C library can't switch stacks (`swapcontext`): `port/ps2/fiber_switch.h` does.
- The game's memory has to be below 2 GiB, and the Java runtime has its own blocks there (a Galaxy S21's
  from 32 to 544 MiB). If no room is left, logcat shows what has it.
- The window's surface goes while the app is in the background, and the game waits.
- The shaders are SPIR-V 1.3, for Vulkan 1.1. Anti-aliasing needs 1.2.
- paraLLEl-GS isn't built.
- Files from the picker have addresses (`content://...`), not paths: `ps2::open_file` opens both, through
  the activity. Android may take the right to read one away later: then it's as if the file was gone.
- There's no `curl`: `host::https_get` (mods' updates) goes through the activity's `download`, by
  Android's own HTTPS.
