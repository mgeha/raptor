# Raptor
Based on the reverse-engineered codebase from Raptor Call Of The Shadows by nukeykt

## About this fork
This is a fork of [skynettx/raptor](https://github.com/skynettx/raptor). It changes:

- **Smooth scrolling.** The game still runs at its original 23 updates per second, but the ground, ships,
  shots and effects are interpolated between them, so the picture moves smoothly on 60 Hz and faster displays.
  Where the renderer supports it, sprites are drawn on the GPU at sub-pixel positions.
- **VSync** as an option in the setup.
- **Lower CPU load.** Wait loops sleep instead of spinning.
- **Steadier system MIDI.** Windows Multimedia, ALSA and CoreMIDI music is sequenced on its own thread.
- **Two new store weapons:** MINI-GUN MK II and LASER TURRET MK II. The original weapons keep their balance,
  and existing pilot saves still load. A pilot who owns a MK II weapon should not be loaded in upstream builds.
- **Fix: shots no longer vanish.** With 70 player shots in flight, all of them disappeared at once, mega bombs
  on their way included. It came from the original code and happened often with the MINI-GUN MK II.
- Regression tests, a sanitizer build and CI for Linux, Windows and macOS.

There are no release builds of this fork yet; build it from source as described under [Build](#build).

## Media
Click on the thumbnail to watch some videos showing the project in action  

[![IMAGE ALT TEXT HERE](https://img.youtube.com/vi/Nt2HfchiudY/0.jpg)](https://www.youtube.com/channel/UCedmTTlonJK5DvkiMpA_teQ)
## Information
Original Raptor Call Of The Shadows author Scott Host is working on a new modernized version of the classic called Raptor Remixed. If you are a Raptor fan it would be cool if you would support the project on Kickstarter. For more information visit [www.mking.com](https://www.mking.com)

## Quick start
Build Raptor as described under [Build](#build) and copy it to a directory of your choice (see [Installing](#installing)).
You then need to obtain the assets (GLB files) of the shareware or full version 1.2 or higher yourself and copy them into that directory or the external system specific directory.
Upstream release builds for Windows, macOS and Android, without the changes of this fork, are available [here](https://github.com/skynettx/raptor/releases/latest).

## Installing
You need the original assets (GLB files) from Raptor Call Of The Shadows shareware or full version 1.2 or higher.
Important: No older versions before 1.2 are compatible! You have to take care of these files yourself.  
The assets can be loaded from the current working directory (Raptor directory) or from the external system specific directory.
The external system specific directories are the following:
```
 Windows: Users\Username\AppData\Roaming\Raptor\  
 Linux: ~/.local/share/Raptor/
 macOS: ~/Library/Application Support/Raptor/
 Android: storage/emulated/0/Android/data/com.raptor.skynettx/files/
```
The config file `SETUP.INI` and the save files are also loaded and saved in these folders.
On other systems that are not officially supported, the Raptor directory is used for loading and saving the config file and the save files.  
Copy the `raptor.exe` (Windows) or `raptor` (Linux or macOS) from the `bin` folder of the build directory to Raptor directory. 
Under Windows also copy `SDL2.dll` to Raptor directory. For Visual Studio builds it is in `include\SDL2-devel-2.28.2-VC\SDL2-2.28.2\lib\x86\` (32 bit)
or `lib\x64\` (64 bit), for MinGW builds in `include\SDL2-devel-2.28.2-mingw\SDL2-2.28.2\i686-w64-mingw32\bin\` (32 bit)
or `x86_64-w64-mingw32\bin\` (64 bit).
Under Linux install lib-sdl2 from the packagemanager of your respective distro. When you use macOS install lib-sdl2 from dmg or from a packagemanager like brew etc. 
On an Android device, the APK can be installed via your preferred file manager.
### Shareware
Copy the following files to Raptor or external system specific directory:  
```
FILE0000.GLB  
FILE0001.GLB  
```
### Full version
Copy the following files to Raptor or external system specific directory:  
```
FILE0000.GLB  
FILE0001.GLB  
FILE0002.GLB  
FILE0003.GLB  
FILE0004.GLB  
```
### Configuration
Raptor has a built-in setup that can be used for configuration at startup.
If you do not run the setup on the first start, a default configuration under Windows, Linux, macOS and Android is applied.
Alternatively, `SETUP.INI` can also be edited manually as follows.
Copy the `SETUP(ADLIB).INI` or the `SETUP(MIDI).INI` (MIDI is currently not supported on Android) file from the root of the repository to external system specific directory (Windows, Linux, macOS and Android) or Raptor directory (only systems that are not officially supported) and rename it to `SETUP.INI`.  
For MIDI support via TinySoundFont (currently not supported on Android), you need a GM-compatible soundfont in SF2 format, e.g., FluidR3_GM.sf2.
You can specify the path to the soundfont in the `SETUP.INI` file:  
`SoundFont=SoundFont.sf2`  
To play with one of the following input devices set `Control=0` under the [Setup] section in the `SETUP.INI` file to:  
`Control=0` Keyboard  
`Control=1` Mouse  
`Control=2` Joystick (Game Controller)  
Haptic (Game Controller rumble support) can be switched off or on under the [Setup] section in the `SETUP.INI` file:  
`Haptic=0`  
`Haptic=1`  
If you want to turn off the menu pointer control via the joystick in mode `Control=2` and enable the new joystick menu control in all 
input modes, set under the [Setup] section in the `SETUP.INI` file:  
`joy_ipt_MenuNew=0`  
`joy_ipt_MenuNew=1`  
System MIDI support (Windows Multimedia, Linux ALSA, macOS CoreAudio and macOS CoreMIDI) can be switched off or on in the [Setup] section in the `SETUP.INI` file:  
`sys_midi=0`  
`sys_midi=1`  
For Windows Multimedia under Windows, the MIDI device is set under the [Setup] section in `SETUP.INI` file:  
`winmm_mpu_device=0`  
Client and port for ALSA MIDI under Linux, is set under the [Setup] section in the `SETUP.INI` file:  
`alsa_output_client=128`  
`alsa_output_port=0`  
To use a software synthesizer with ALSA MIDI, install for example timidity and soundfont-fluid from the packagemanager of your distro.  
CoreAudio support on macOS with software synthesizer DLS synth can be switched off or on under the [Setup] section in the `SETUP.INI` file:  
`core_dls_synth=0`  
`core_dls_synth=1`  
If you want to use CoreMIDI under macOS, `core_dls_synth=0` must be switched off in the `SETUP.INI` file.  
You can set the CoreMIDI port under the [Setup] section in the `SETUP.INI` file as follows:  
`core_midi_port=0`  
To display the text mode ending screen after the game quits in fullscreen mode set under the [Video] section in the `SETUP.INI` file:  
`txt_fullscreen=0`  
`txt_fullscreen=1`  
To sync the output to the display refresh (VSync) set under the [Video] section in the `SETUP.INI` file:  
`vsync=0`  
`vsync=1`  
Smooth scrolling (on by default, works best with VSync) can be switched off or on under the [Video] section in the `SETUP.INI` file:  
`smooth_scroll=0`  
`smooth_scroll=1`  
Both can also be set in the built-in setup under Additional Features.
With smooth scrolling, sprites are drawn on the GPU at sub-pixel positions. Renderers without the needed blend modes
(e.g. the software renderer) fall back to whole-pixel sprites. To always use the fallback, set under the [Video] section in the `SETUP.INI` file:  
`smooth_sprites=0`  
To disable or enable the display of the setup at startup set under the [Setup] section in the `SETUP.INI` file:  
`setup_menu=0`  
`setup_menu=1`  

## Build
The project supports the compilers msvc, gcc and clang.  
When you have installed git on your system you can clone the repository by type in `git clone https://github.com/mgeha/raptor.git`.
The following steps apply to Windows, Linux, and macOS. For Android, please continue reading in the Android section.
CMake is required to generate project files or makefiles.
In the root of the repository type:
```
mkdir build
cd build
```
Subsequently, a project file of your choice or a makefile can be generated using CMake.
`-DCMAKE_BUILD_TYPE=Release` can be replaced with `-DCMAKE_BUILD_TYPE=Debug` for Debug or Release configuration.

### Windows
A project file for Visual Studio 2022 is created as follows:
```
# 32 bit
cmake -G "Visual Studio 17 2022" -A Win32 ..
# or 64 bit
cmake -G "Visual Studio 17 2022" -A x64 ..
```
Build it in Visual Studio, or on the command line with (Visual Studio ignores `CMAKE_BUILD_TYPE`):
```
cmake --build . --config Release
```
With MinGW-w64 (GCC), a makefile is created and built as follows:
```
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release ..
cmake --build .
```
The MinGW build links the GCC runtime statically, so `SDL2.dll` is the only DLL it needs.

### Linux
Please remember to install the required dependencies SDL2 and ALSA. On Debian or Ubuntu these are the packages `libsdl2-dev` and `libasound2-dev`.  
To build for the native system architecture, type the following:
```
cmake -DCMAKE_BUILD_TYPE=Release ..
```
Or, to force a 32-bit build on a 64-bit multilib system, type:
```
cmake -DCMAKE_CXX_FLAGS=-m32 -DCMAKE_C_FLAGS=-m32 -DCMAKE_BUILD_TYPE=Release ..
```
Then type in the following:
```
make
```

### macOS
Install the required dependencies lib-sdl2. Replace `-DCMAKE_OSX_ARCHITECTURES=x86_64` with `-DCMAKE_OSX_ARCHITECTURES=arm64` to define the target architecture.
Type in:
```
cmake -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_BUILD_TYPE=Release ..
make 
```
Alternatively, an Xcode project file can also be created:
```
cmake -G "Xcode" -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_BUILD_TYPE=Release ..
```

### Tests
Desktop builds include regression tests for sprite drawing, the GPU sprite renderer and the music thread.
They use synthetic data and need no GLB files, soundfonts or MIDI devices. After building, run from the repository root:
```
ctest --test-dir build --output-on-failure
# Visual Studio builds:
ctest --test-dir build -C Release --output-on-failure
```
The GPU test is skipped if no suitable renderer is available; set `RAPTOR_REQUIRE_GPU_TEST=1` to make it fail instead.
`-DBUILD_TESTING=OFF` leaves the tests out. With GCC or Clang, `-DRAPTOR_SANITIZE=ON` builds with
AddressSanitizer and UndefinedBehaviorSanitizer.

### Android
Make sure CMake is installed in your Android Studio environment.
If this is the case, open the `android\` project folder in Android Studio and build the APK.

## License
Raptor is licensed under the [GPLv2](https://github.com/skynettx/raptor/blob/master/LICENSE) or later.  
Raptor for Android is licensed under the [GPLv3](https://github.com/skynettx/raptor/blob/master/pkg/android/license/LICENSE) to be compatible with Apache 2.0 licensed libraries.

## FAQ
1. No audio under Linux:  
Make sure you get all the necessary ALSA and or PulseAudio dependencies from the packagemanager of your distro. 
2. Where can i change the video settings:  
The video settings can be set in the config file `SETUP.INI`. To toggle fullscreen mode on edit under the [Video] section `fullscreen=0`
to `fullscreen=1`. Or aspect ratio mode off `aspect_ratio_correct=1` to `aspect_ratio_correct=0`. 

## Thanks
Special thanks to [nukeykt](https://github.com/nukeykt) and [wel97459](https://github.com/wel97459) for their great work on the reconstructed source code.
Big thanks to [Scott Host](https://www.mking.com) for his great support.
Also many thanks to [schellingb](https://github.com/schellingb) for the great TinySoundFont library and to all contributors from the
[chocolate-doom project](https://github.com/chocolate-doom) for the awesome libtextscreen.


 




