# Debugging on Android

How to run OpenCPN in the Android emulator, install a local build of the plugin
into it and find out why it does not work. Tested on Linux with a x86_64 CPU.

- [What you need](#what-you-need)
- [Get the OpenCPN APK](#get-the-opencpn-apk)
- [Build the plugin](#build-the-plugin)
- [Start the emulator](#start-the-emulator)
- [Install the plugin](#install-the-plugin)
- [Debug](#debug)
- [Useful tricks](#useful-tricks)
- [Troubleshooting](#troubleshooting)

## What you need

- The tools and libraries needed to [build the plugin](INSTALL.md), including
  `gettext`
- [Android Studio](https://developer.android.com/studio) or just its
  [command line tools](https://developer.android.com/studio#command-line-tools-only)
- Hardware acceleration of the emulator, on Linux
  [KVM](https://developer.android.com/studio/run/emulator-acceleration)
- About 15 GB of disk space

All the commands below expect these variables, set them in every terminal you use:

```bash
export ANDROID_HOME=$HOME/Android/Sdk
export NDK_HOME=$ANDROID_HOME/ndk/26.1.10909125
export PATH=$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH
# The emulator adb talks to, important if more devices are connected
export ANDROID_SERIAL=emulator-5580
APP=org.opencpn.opencpn
FILES=/sdcard/Android/data/$APP/files
```

Install the NDK, the emulator and the system image:

```bash
sdkmanager "platform-tools" "emulator" "ndk;26.1.10909125" \
  "system-images;android-31;google_apis;x86_64"
```

The choice of the image matters. OpenCPN and its plugins exist only for ARM, and we
need root access to install a plugin by hand:

| Image                                         | Usable                                  |
| --------------------------------------------- | --------------------------------------- |
| `system-images;android-31;google_apis;x86_64` | Yes, runs arm64 code                    |
| `system-images;android-30;google_apis;x86`    | Yes, runs armhf code                    |
| `default` and `google_atd` images             | No, they can't run ARM code             |
| `google_apis_playstore` images                | Only to get the APK, no root access     |

## Get the OpenCPN APK

OpenCPN for Android is distributed through
[Google Play](https://play.google.com/store/apps/details?id=org.opencpn.opencpn).
Install it on any 64-bit ARM device with USB debugging enabled, or in an emulator with a
`google_apis_playstore` image, and copy it from there. `adb devices` lists the serial
numbers:

```bash
adb -s <serial> shell pm path org.opencpn.opencpn
adb -s <serial> pull <the path printed above, without "package:"> opencpn.apk
```

The architecture of the APK must match the one of the plugin you build. Check it with
`unzip -l opencpn.apk | grep libgorp`, it is in `lib/arm64-v8a` or `lib/armeabi-v7a`.

## Build the plugin

```bash
git submodule update --init
cmake -B build-android -S . \
  -DCMAKE_TOOLCHAIN_FILE=cmake/android-aarch64-toolchain.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-android -j$(nproc)
```

- `RelWithDebInfo` keeps the debug symbols, they are stripped from other builds.
- Use `cmake/android-armhf-toolchain.cmake` and another build directory for 32-bit ARM.
- The first run downloads the prebuilt OpenCPN, wxWidgets and Qt libraries to `cache`. Set
  another place with `-DOCPN_ANDROID_CACHEDIR=<directory>` to share them among plugins.

The files to install end up in `build-android/app`.

## Start the emulator

Create the virtual device, only once:

```bash
echo no | avdmanager create avd -n opencpn -d pixel_tablet \
  -k "system-images;android-31;google_apis;x86_64"
```

Start it and wait for it to boot:

```bash
emulator -avd opencpn -port 5580 -gpu host >emulator.log 2>&1 &
adb wait-for-device shell 'until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 1; done'
```

Install OpenCPN and start it for the first time, it creates its configuration:

```bash
adb install -g opencpn.apk
adb shell am start -n $APP/org.opencpn.MyQtActivity
```

Accept the disclaimer and continue once the chart is shown. The device keeps everything after it is switched off,
the next time just start it.

## Install the plugin

The plugin manager of OpenCPN installs only plugins from its catalog. This function puts
the files of a local build to the same places and restarts OpenCPN. Paste it to the
terminal, together with the variables above:

```bash
deploy() ( # usage: deploy <build directory>
  set -e
  home=/data/data/$APP
  lib=$(find "$1/app" -path '*/lib/opencpn/*_pi.so')
  name=$(basename "$lib")
  data=$FILES/plugins/$(basename "$lib" .so | sed 's/^lib//')

  adb root >/dev/null
  adb wait-for-device
  adb shell am force-stop $APP
  adb shell "mkdir -p $home/manPlug $data; rm -rf $data/data $FILES/load_stamps/*"
  adb push "$lib" $home/manPlug/
  adb push "$(find "$1/app" -path '*/share/opencpn/plugins/*/data')" "$data/"
  # The files must belong to OpenCPN and have the same SELinux label as its own
  adb shell "uid=\$(stat -c %u $home)
    chown -R \$uid:\$uid $home/manPlug; restorecon -R $home/manPlug
    chown -R \$uid:ext_data_rw $data; chcon -R \$(stat -c %C $FILES) $data
    grep -qF '[PlugIns/$name]' $FILES/opencpn.conf ||
      printf '\n[PlugIns/$name]\nbEnabled=1\n' >>$FILES/opencpn.conf"
  adb shell am start -n $APP/org.opencpn.MyQtActivity
)
deploy build-android
```

Repeat only the last line after every build. The translations are not installed.

The function is not specific to DashboardSK. If you want to feed it with NMEA data instead
of Signal K, build and `deploy` [NSK](https://github.com/nohal/nsk_pi) the same way.

## Debug

### Logs

```bash
adb shell tail -n 100 -f $FILES/opencpn.log             # The log of OpenCPN
adb shell grep "'Loading PlugIn'" $FILES/opencpn.log    # Was the plugin found?
adb logcat --pid=$(adb shell pidof $APP)                # Everything else
```

- `wxLogMessage()` writes to `opencpn.log`, but the last messages before a crash are lost.
- `qDebug("...")` from `<QtCore/QDebug>` writes to logcat under the tag `libgorp.so` and
  survives a crash. Qt is available only on Android, so keep it inside of
  `#ifdef __ANDROID__`.

### Crashes

```bash
adb logcat -d -b crash    # Show the crashes
adb logcat -b crash -c    # Forget them
```

**On a x86 computer the stack trace is useless and a debugger can't be attached.** The ARM
code is translated and Android sees just the translator, `libndk_translation.so`. What helps:

- Narrow the place down with `qDebug()`.
- Try to reproduce the problem on the desktop, in the tests or with the
  [sanitizers](README.md#sanitizers-support).

Traces from a device with an ARM processor contain our code. `ndk-stack` adds the functions
and lines, `build-android` must be exactly the build which crashed:

```bash
adb logcat -d -b crash | $NDK_HOME/ndk-stack -sym build-android
```

To install a local build with `deploy`, such a device must allow `adb root`. Phones and tablets
normally do not. On a Mac with Apple silicon the emulator with the image
`system-images;android-31;google_apis;arm64-v8a` should do, but we did not try it.

### Pages in the web view

The preferences are a web page on Android. Open it in OpenCPN and go to
`chrome://inspect` in Chrome or Chromium on your computer to get the usual developer tools.

### Configuration

OpenCPN overwrites its configuration, stop it before you change something:

```bash
adb shell am force-stop $APP
adb pull $FILES/opencpn.conf                   # OpenCPN
adb pull $FILES/DashboardSK_pi/config.json     # DashboardSK
```

Put it back like this. After `adb push` the file would belong to root and OpenCPN would
start with the default configuration:

```bash
adb shell "cat >$FILES/opencpn.conf" <opencpn.conf
```

## Useful tricks

- **Live data:** the emulator reaches your computer at `10.0.2.2`. Provide NMEA 0183 or
  Signal K on a port there and add a network connection to that address in OpenCPN. It is
  the same as `127.0.0.1` on your computer.
- **Screenshot:** `adb exec-out screencap -p >screenshot.png`
- **Tap:** `adb shell input tap <x> <y>`, long press:
  `adb shell input swipe <x> <y> <x> <y> 1200`
- **Day, dusk, night:** set `nColorScheme` in `opencpn.conf` to 1, 2 or 3.
- **Throw away all changes on exit:** start the emulator with `-read-only`.
- **No window:** start the emulator with `-no-window`, for example on a remote machine.
- **Switch it off:** `adb emu kill`

## Troubleshooting

- **The emulator crashes when it starts:** use `-gpu host`. The software rendering does not
  work where SELinux denies `execheap`, for example on Fedora.
- **`adb root` says it can't run as root in production builds:** the image is
  `google_apis_playstore`, use `google_apis`.
- **The APK can't be installed, `INSTALL_FAILED_NO_MATCHING_ABIS`:** the image can't run the
  architecture of the APK, see [What you need](#what-you-need).
- **The plugin is not loaded:** look for its name in `opencpn.log`. OpenCPN does not try again
  a plugin which crashed while loading until its file in `$FILES/load_stamps` is deleted,
  `deploy` does that. `cannot locate symbol` means that the plugin uses something OpenCPN
  does not export.
- **`adb: more than one device/emulator`:** set `ANDROID_SERIAL`, see
  [What you need](#what-you-need).
- **The build does not find the NDK:** set `NDK_HOME` and delete the build directory.
