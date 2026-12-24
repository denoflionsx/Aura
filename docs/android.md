# Aura on Android

Aura requires Android 10 or newer, a 64-bit ARM device and Vulkan 1.0 or newer.
Play with the on-screen controls or a controller (Bluetooth or USB).

## Touch controls

- Left thumb: the stick appears where it lands. The D-pad is beside it, and takes its place in menus.
- Right thumb: the PS2 buttons. Drag anywhere else to turn the camera, pinch to zoom.
- With **Aura Settings → Game → Auto-attack** on, an **AUTO** button turns the attacking on and off.
- In menus: tap a row to choose it, drag to scroll.
- The button at the top centre, or Android's Back, opens Aura's menu. Tap beside it to close it.
- Using a controller hides the controls; a touch brings them back.
- Typing: the phone's keyboard opens for a name, an address or a window's text box. Put away, it comes back
  with a tap (in a window: on the box).
- Online: **CHAT** at the top opens the chat; tap it again, or put the keyboard away, to close it.

**Game → Controller** has their size and when they show. On a computer with a touch screen, set
**On-screen controls** to *After any touch*.

## Build

On Linux or WSL, with the tools of [Building Aura](building.md) and `slangc`:

```sh
bash tools/fetch_android.sh --accept-sdk-license
bash tools/build_ffmpeg.sh android
python3 tools/build_android.py
```

The first puts Google's NDK, build tools and bundletool and a JDK in `~/tools/android` (`ANDROID_TOOLS` names another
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

The second makes `dist/Aura-VERSION-android-arm64.apk` (`tools/release.py` includes it): without the testing switches, and without `args` (below).
Its licenses are in the app and in `dist/licenses`, and the library with its symbols beside it. It stops without
`slangc` or the movies' FFmpeg; `--without-movies` packages it without the second.

Its version is the commit's tag: 2026.12.24 at `v2026.12.24`. Four commits later it's 2026.12.24-4-g and the commit.

GitHub signs the releases it builds ([building.md](building.md#releases-by-github)) with the same key, kept as two
secrets of the repository's `android-release` environment, which only `online` may use: `ANDROID_RELEASE_KEY` (the
keystore in base64) and `ANDROID_RELEASE_KEY_PASSWORD`. Give the environment a required reviewer, or anyone who can push to
`online` can sign with it. GitHub never shows a secret again: it is no copy of the key.

A debug build's key is another one. To move a phone from a debug build of this computer to the release and keep its
saves, install this once; releases install over it:

```sh
python3 tools/build_android.py --release --over-debug
adb install -r build/android-release/Aura.apk
```

### For Google Play

Google Play takes an app bundle (`.aab`), and makes the APK players get from it. `bundletool` builds it, still without Gradle:

```sh
python3 tools/build_android.py --make-upload-key
python3 -I tools/package.py android-arm64 --bundle
```

The first makes the upload key, once: `~/.config/aura/android-upload.keystore`, its password beside it
(`AURA_ANDROID_UPLOAD_KEY` names another place). It only shows Google that a bundle is ours, and Google can replace a
lost one. The second makes `dist/Aura-VERSION-android-arm64.aab` beside the APK. The bundle has the function names for
Play's crash reports, and `assets/store.txt`, which tells the app that its updates come from Play.

The releases GitHub builds have one too, in the run's files (`play-bundle`, 90 days), once `android-release` has two
more secrets: `ANDROID_UPLOAD_KEY` (`base64 -w0 ~/.config/aura/android-upload.keystore`) and
`ANDROID_UPLOAD_KEY_PASSWORD` (what's in `android-upload.keystore.password`). Without them it only warns.

Players get the app signed with Play's *app signing key*. Unless you give Play the release key for that, before
the first open testing or production release, Google makes another, and neither Play's app nor the APK from here
installs over the other: players would have to uninstall, and lose their saves.

Play takes each version code once. It's the commit's time in minutes, so a new upload needs a new commit.

### Uploads to Google Play

Once a release is public and the server runs it, **Actions → Google Play → Run workflow** on `online`, with its version,
sends its bundle to Play's internal testing track (`.github/workflows/play.yml`, `tools/play_upload.py`). It isn't sent
sooner: players need the server's version to play online.
Play takes bundles by API only once the app has one: upload the first in the Play Console, after giving Play the
release key (above). Then, once:

1. In the [Google Cloud console](https://console.cloud.google.com/), make a project (or take one), and turn on the
   **Google Play Android Developer API** in **APIs & Services → Library**.
2. In **IAM & Admin → Service accounts**, make a service account. It needs no role in the project. In its **Keys**
   tab, **Add key → Create new key → JSON**: the file it downloads is the key.
3. In the Play Console's **Users and permissions**, **Invite new users** with the service account's email. Under
   **App permissions**, add the app with **Release apps to testing tracks** (and **Release to production** for
   `production`), then **Invite user**.
4. In `android-release`, add the secret `PLAY_SERVICE_ACCOUNT_JSON`: the whole JSON file. Delete the file after.

Two variables of `android-release` change what it does:

| Variable | Default | |
| --- | --- | --- |
| `PLAY_TRACK` | `internal` | `alpha` is closed testing, `beta` open testing, or `production` |
| `PLAY_RELEASE_STATUS` | `completed` | `draft`: the release waits in the Play Console for you to roll it out |

While the app is a draft in Play, with nothing rolled out on any track, Play takes only `draft` releases. A new
service account can take a day before Play lets it in. Play takes each version code once, so sending a version again
fails once its bundle is there.

## Install

Turn on USB debugging in the phone's developer options, then:

```sh
adb install -r build/android/Aura.apk
```

Choose the four disc images from one region (US, PAL, JP or KR) in Android's file picker.
Select them together or one by one from the phone or a USB drive. Allow 7.5 GB of free space
in addition to the images. Keep Aura open during setup. Afterward you can remove the images.

Under **Aura Settings → Game**, choose **Language** to switch languages or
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

## Online

Online play is the same as on a computer, on the same servers: choose The World on the desktop. Games and
servers need the same version of Aura, so update the app when a server does. Aura Settings' Updates page
looks for a new version (`android-arm64` in `update.json`); **Download** opens it in the browser, and Android
installs it. The app from Google Play is updated by Play: it doesn't look at start, and its page has **Google Play** in place of Download.

The connection lasts while you're briefly in another app (three minutes on a Galaxy S21). If Android stops Aura
in the background for longer than ten seconds, the server lets you go: the game says so when you're back, and you
sign in to The World again. There's no Discord status.

## Test

```sh
adb shell am start -S -n online.dothack.aura/.AuraActivity -e args "'env:IMOQ_PERF_LOG=1'"
adb pull /sdcard/Android/data/online.dothack.aura/files/imoq.log
adb logcat -d -s Aura SDL libc DEBUG
```

`args` takes the game's options, and `env:NAME=VALUE` for the environment's. A crash report names
`libmain.so(+0x...)`: give that offset to the NDK's
`llvm-symbolizer --obj=build/android/native/libmain.so`.

Online, with nothing listening outside the phone: build the server for Android (`rustup target add
aarch64-linux-android`; in `mmo/`, `cargo build --release --target aarch64-linux-android -p imoq_mmo -p
imoq_mmo_bot`, with `CC_aarch64_linux_android`, `AR_aarch64_linux_android` and
`CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER` naming the NDK's `aarch64-linux-android29-clang` and `llvm-ar`),
push both and its small `base.zip` to `/data/local/tmp`, run it there with `--bind 127.0.0.1 --lobby none
--no-websocket --any-content`, and start the game with `--lobby none --join 127.0.0.1:PORT`.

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
- Modern lighting depends on GPU limits and image formats. Devices without FP16 or subgroup
  operations use FP32 shaders. MSAA needs Vulkan 1.2 or Vulkan 1.1 with `VK_KHR_create_renderpass2`
  and `VK_KHR_depth_stencil_resolve`.
- paraLLEl-GS isn't built.
- Files from the picker have addresses (`content://...`), not paths: `ps2::open_file` opens both, through
  the activity. Android may take the right to read one away later: then it's as if the file was gone.
- There's no `curl`: `host::https_get` (mods' updates) goes through the activity's `download`, by
  Android's own HTTPS.
