#!/usr/bin/env bash
# Fetches the Android build's tools into ANDROID_TOOLS (~/tools/android): a JDK, the NDK, the SDK's
# build tools and platform, bundletool (Google Play's app bundles), and adb for Windows (a phone on USB is
# seen there, not in WSL).
# They're Google's under the Android SDK License Agreement (https://developer.android.com/studio/terms):
# pass --accept-sdk-license to say you accept it. The JDK is Eclipse Temurin; bundletool is Apache-2.0.
set -euo pipefail
[[ ${1:-} == --accept-sdk-license ]] || { sed -n '2,6s/^# //p' "$0"; exit 2; }
out=${ANDROID_TOOLS:-$HOME/tools/android}
mkdir -p "$out/download"
google=https://dl.google.com/android/repository
fetch() { # folder, url, checksum, its tool
    [[ -e $out/$1 ]] && return
    local file=$out/download/${2##*/}
    echo "$3  $file" | "$4" -c --status 2>/dev/null || curl -fL --silent --show-error --proto =https -o "$file" "$2"
    echo "$3  $file" | "$4" -c --quiet
    local into=$out/.$1.new
    rm -rf "$into"; mkdir -p "$into"
    case $file in
        *.zip) python3 -I - "$file" "$into" <<'P'
import os, stat, sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z: # (Python's own extractall drops modes and links)
    root = os.path.realpath(sys.argv[2])
    for i in z.infolist():
        mode, to = i.external_attr >> 16, os.path.join(root, i.filename)
        if not os.path.realpath(os.path.dirname(to)).startswith(root):
            sys.exit("unsafe path " + i.filename)
        if stat.S_ISLNK(mode):
            os.makedirs(os.path.dirname(to), exist_ok=True)
            os.symlink(z.read(i).decode(), to)
        else:
            z.extract(i, root)
            if mode and not i.is_dir():
                os.chmod(to, mode & 0o777)
P
        ;;
        *.jar) mkdir "$into/$1"; cp "$file" "$into/$1/$1.jar" ;;
        *) tar -xzf "$file" -C "$into" ;;
    esac
    mv "$into"/* "$out/$1" # (each archive holds one folder)
    rmdir "$into"
    echo "$1: ready"
}
fetch jdk "https://github.com/adoptium/temurin21-binaries/releases/download/jdk-21.0.13.1%2B2/OpenJDK21U-jdk_x64_linux_hotspot_21.0.13.1_2.tar.gz" bb8a93f9ae6e7a693b2b721e85dbeff26ae1a77447985a8d7afcdd9c7cf6222e sha256sum &
fetch ndk $google/android-ndk-r28c-linux.zip a7b54a5de87fecd125a17d54f73c446199e72a64 sha1sum &
fetch build-tools $google/build-tools_r36_linux.zip b0b6376977657e8ad9b969bacf4093601da2c6fb sha1sum &
fetch platform $google/platform-36_r02.zip 2c1a80dd4d9f7d0e6dd336ec603d9b5c55a6f576 sha1sum &
fetch bundletool https://github.com/google/bundletool/releases/download/1.18.3/bundletool-all-1.18.3.jar a099cfa1543f55593bc2ed16a70a7c67fe54b1747bb7301f37fdfd6d91028e29 sha256sum &
fetch platform-tools-windows $google/platform-tools_r37.0.3-win.zip 7fea85bc18d0480bc81d3603952d666f49496e5a sha1sum &
for job in $(jobs -p); do wait "$job"; done
echo "Android tools in $out"
