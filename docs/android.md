# Aura on Android

An early version: the same game as on a computer, as an app. It needs Android 10, a 64-bit ARM phone with
Vulkan 1.1, and a controller (Bluetooth or USB). Touches work as a mouse. There are no touch controls yet.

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
copy `memcard/` away first, since uninstalling deletes the app's folder.

## Install

Turn on USB debugging in the phone's developer options, then:

```sh
adb install -r build/android/Aura.apk
```

Start the app once, so Android makes its folder; it says the game data isn't there. Copy over the
`base.zip` a computer's Aura made (about 6 GB):

```sh
adb push base.zip /sdcard/Android/data/online.dothack.aura/files/
```

That folder is the game's, as the executable's is on a computer: `imoq.ini`, `memcard/`, `mods/`,
`imoq.log` and the logs before it.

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

Not there yet: choosing disc images on the phone, touch controls, and downloads (mod updates).
