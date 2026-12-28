# Android

An ARM64 NativeActivity APK using Tempest's Android backend and generated Gradle project. Controller input is not included yet.

Menus support direct touch input: tap entries to select them, tap choices to step through them, and drag sliders to adjust them. The UI scales to the device density and fits within the screen. Journal dialogs and text entry are not included yet.

## Touch controls

- Left side: movement stick. Pushing it up or to a side runs forward and steers, pulling it down walks back. The settings can make left and right sidestep instead. In lock picking, push it left and right, or back to stop.
- Right side: drag to turn and look around.
- Tap on the right side: talk, take, open and use. With a drawn weapon it attacks; hold still to aim a bow or charge a spell. The settings can show a button for this instead.
- Double tap on the right side: jump, if turned on in the settings. Without a drawn weapon, a single tap then acts after a short delay. With a drawn weapon, taps only attack, unless the action button is shown.
- Sword: draw or put away the weapon. Hold it to choose between the equipped weapons and spells.
- Arrows left and right: side attacks, or the next target while aiming. Shield: parade.
- Jump and sneak are next to the action button. Game menu, inventory, quick save (floppy disk) and quick load (floppy disk with an arrow) are at the top right. Quick load appears once there is a quick save, also in the main menu, and asks before it loads.
- Inventory: tap an item to select it, tap it again to use or move it. Hold a selected item to move more of it when trading or looting. Drag to scroll.
- Menus: buttons move the selection up and down and select, tapping an entry works as well.
- Savegames get a name with a number and the time in the game, for example `001-Day 3 14:20`. Tapping a used slot shows the new name, a second tap replaces the savegame.
- Conversations: buttons skip the current line or move the selection up and down. Tapping elsewhere confirms the selected choice.
- Gear at the top right: settings for the touch controls. Drag the stick and the buttons to move them, tap one to select it, and change its size or hide it. The menu also has the size and opacity of all buttons, look sensitivity, inverted look, a fixed or floating stick, what the stick and a tap do, a frame limit, the frame rate display and a switch for the quick save and quick load buttons. `Menus` shows the buttons for menus, conversations and documents. The settings are stored per game in the `TOUCH` section of `Gothic.ini`.

The Back button works like Escape. The Gothic 2 control scheme is always used, also for Gothic 1.

## Build

Install JDK 17, Gradle 8.9, CMake 3.22.1 or newer, Ninja and the Android SDK with SDK 35, build-tools 35.0.0, NDK 27.0.12077973 and SDK CMake 3.22.1. Set `JAVA_HOME`, `ANDROID_HOME` and `VULKAN_SDK`. Put Gradle, Ninja and the host Vulkan SDK's `glslangValidator` on `PATH`. Vulkan headers come from the host SDK; Android links the NDK's Vulkan loader.

Clone with `git clone --recursive https://github.com/Try/OpenGothic.git`, or run `git submodule update --init --recursive` in an existing checkout. Replace `/path/to/ndk` below with the NDK installation directory. The same commands work in PowerShell and a Linux shell.

```sh
cmake -S . -B build/android -G Ninja -DCMAKE_TOOLCHAIN_FILE=/path/to/ndk/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DCMAKE_BUILD_TYPE=Release
cmake --build build/android --target OpenGothic-apk
```

APK: `build/android/OpenGothic-apk/build/outputs/apk/release/OpenGothic-apk-release.apk`. Use `-DCMAKE_BUILD_TYPE=Debug` for a debuggable APK under `outputs/apk/debug/OpenGothic-apk-debug.apk`. Desktop builds do not invoke the APK helper or require Android tools.

## Install and game files

Use a legally owned Gothic II: Night of the Raven installation. No game files are included in the APK. Copy the installation folder to the device, for example to `Download` over USB. In the app, tap `Add game` and select the folder that directly contains `Data`, `_work` and `System`. The app copies these three folders into its own storage, so the original can be deleted afterwards.

Several games can be added, for example the original game and a modded copy. Each entry has its own files, saves and settings. `Edit` in the menu of an entry changes its name and selects the mod `.ini` from `System` to start with. `Delete` removes the entry with its files and saves.

`Export saves` writes the savegames and settings of an entry to a zip file. `Import saves` reads such a zip file or single `save_slot_*.sav` files, also from OpenGothic on a computer. It lists the savegames that would be replaced before it changes anything.

```sh
adb install -r build/android/OpenGothic-apk/build/outputs/apk/release/OpenGothic-apk-release.apk
adb shell am start -n org.opengothic.app/.MainActivity
adb logcat -s app AndroidRuntime DEBUG
```

Game files use app-specific external storage, without storage permissions. Logs, saves and writable settings are kept per game in the app's internal files directory. Uninstalling removes both directories. Ray tracing and mesh shading are disabled for this initial Android build.

The game runs in its own process, so the start screen survives a crash. `Save log` in the menu writes a report to a file of your choice: device and Android version, how the last processes ended, `crash.log`, `log.txt` and the app's logcat.

With a debug APK, read the file log using `adb shell run-as org.opengothic.app cat files/games/<id>/log.txt`, where `<id>` is the folder of the game.
