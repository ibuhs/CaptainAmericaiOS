# CaptainAmericaiOS

**Captain America: Super Soldier for Xbox 360, statically recompiled to native ARM64 for iOS with direct Metal rendering.**

ReXGlue translates the game's executable. The app reads levels, movies and sound from the player's own disc image. This repository contains the build scripts, host code and patches. Keep the image, generated sources, compiled app, signing material and shader recordings private.

The game is also in [Xenith](https://github.com/ibuhs/Xenith), one app for all of these ports.

## Contents

[Status](#status) · [How it works](#how-it-works) · [What you need](#what-you-need) · [Build](#build) · [Install and run](#install-and-run) · [Controls](#controls-hud-and-settings) · [Performance](#performance) · [Technical notes](#technical-notes) · [Repository layout](#repository-layout) · [License](#license)

## Status

| Area | Observed behavior |
| --- | --- |
| macOS | Title, save slot creation, menus, a new game, the opening scene and about 20 minutes of the prologue in the trenches, with fights, a defeat and a restart from the checkpoint. Continue Game loaded the save after a restart. The renderer paused and resumed |
| iPhone Duo | In Xenith, 7.7 minutes from the title into the prologue at 60 FPS. In the game's own app, the title and menus at 60 FPS, and the game came back at 60 FPS after 30 seconds in another app |
| Xenith on macOS | Started twice in one process with Assassin's Creed III in between. Each start returned to the library |
| Disc | The executable's hash verified |

### Known issues

The campaign has been played on the Mac only in the prologue. Later chapters have not been reached, and the challenge maps open only after the campaign unlocks them. The story levels are packed into `DATA.0` to `DATA.2` on the disc, and no level select was found, so the recorded shaders cover the menus and the prologue as far as it was played.

## How it works

```mermaid
flowchart LR
  ISO[Disc image] --> V[Verify and stage]
  V --> X[default.xex]
  X --> R[ReXGlue] --> C[C++] --> A[ARM64 app]
  ISO --> A
  A --> M[XeniOS Metal renderer]
```

| Component | Role |
| --- | --- |
| CPU | ReXGlue 0.13.1 translates PowerPC functions ahead of time |
| GPU | The Metal driver translates Xbox 360 shaders and records pipelines |
| System | The patched runtime handles guest memory, files and input. RemoteIO plays sound on iOS |

## What you need

Use an Apple Silicon Mac with Xcode, the iPhoneOS SDK, CMake 3.25 or later, Ninja, Python 3, the ReXGlue 0.13.1 ARM64 SDK, MoltenVK and a Release Ninja build of XeniOS. The Metal driver requires iOS 26 or later. Use your own development signing identity and provisioning profile.

### Verified disc revision

| Title ID | Media ID | Version | Disc |
| --- | --- | --- | --- |
| 53450858 | 74041439 | 0.0.0.2 | 1 of 1 |

[disc-manifest.json](disc-manifest.json) pins the executable hash.

## Build

Run from the project root. Use a private working directory under `local/`.

### 1. Translate the game code

```sh
rexglue_sdk='/path/to/extracted/rexglue-sdk'
iso='/path/to/Captain America Super Soldier.iso'
python3 stage.py "$iso"
(cd local && "$rexglue_sdk/bin/rexglue" codegen cass_manifest.toml)
```

`stage.py` verifies the disc and extracts `default.xex`. Codegen translates about 32,500 functions.

### 2. Build the iOS runtime

The released ReXGlue 0.13.1 libraries target macOS, so the runtime is built from source with the [runtime patches](runtime-patches) applied. Set `moltenvk_ios` to the full path of `static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a` in the MoltenVK package.

```sh
git clone --branch v0.13.1 --recurse-submodules \
  https://github.com/rexglue/rexglue-sdk.git local/rexglue-source
for patch in runtime-patches/*.patch; do
  git -C local/rexglue-source apply "$PWD/$patch" || exit 1
done
moltenvk_ios='/path/to/ios-arm64/libMoltenVK.a'
ios_sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S local/rexglue-source -B local/rexglue-source/out/build/ios-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_MACOSX_BUNDLE=OFF \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
  -DIconv_IS_BUILT_IN=OFF -DIconv_LIBRARY="$ios_sdk/usr/lib/libiconv.tbd" \
  -DREXGLUE_IOS_MOLTENVK_LIBRARY="$moltenvk_ios"
cmake --build local/rexglue-source/out/build/ios-arm64 --parallel 8 --target \
  rexapp rexxam rexxbdm rexfilesystem rexapu rexhid rexui rexgpu-xenos-vulkan \
  rexapu-sdl3 rexhid-sdl3 rexui-sdl3
```

The app expects the finished `.dylib` files in `local/rexglue-source/out/ios-arm64`.

### 3. Build the Metal driver

Build XeniOS for iOS first. The driver applies the [renderer patches](metal-driver/patches) to local copies of the affected source files. When Xcode has replaced the SDK version the XeniOS build was configured with, the scripts use the installed SDK.

```sh
XENIOS_SOURCE='/path/to/XeniOS' \
XENIOS_BUILD='/path/to/XeniOS/ios-release-build' \
REXGLUE_SDK="$rexglue_sdk" \
  metal-driver/build-ios.sh
```

The result is `local/xenios-gpu/ios/librexgpu-xenos-metal.dylib`.

### 4. Build the app

```sh
cmake -S ios-app -B local/build-ios -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -DREXGLUE_SDK="$rexglue_sdk" -DREXGLUE_IOS_SOURCE="$PWD/local/rexglue-source" \
  -DCASS_METAL_DRIVER="$PWD/local/xenios-gpu/ios/librexgpu-xenos-metal.dylib"
cmake --build local/build-ios --parallel 8
```

Place your own recorded `53450858.xsh` and `53450858.metal.xpso` in `local/shader-store/` before configuring to bundle them. Without recordings the app builds each pipeline on first use. See [Shader compilation](#shader-compilation).

### Windowed macOS build for testing

Build XeniOS for macOS with Ninja and LTO disabled. Set `XENIOS_SOURCE` and `XENIOS_BUILD` to the source and Mac build directories, respectively.

```sh
REXGLUE_SDK="$rexglue_sdk" sh metal-driver/build-mac.sh
cmake -S local -B local/build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -Drexglue_DIR="$rexglue_sdk/lib/cmake/rexglue"
cmake --build local/build-mac --parallel 8
cp local/xenios-gpu/librexgpu-xenos-metal.dylib local/build-mac/
local/build-mac/cass --app.root="$PWD/local/mac-run" --title.game_root="$iso" \
  --gpu.driver=metal --apu.mute=true --ui.fullscreen=false --hid.shared_pads=true --kernel.headless=true
```

`CASS_INPUT=<file>` attaches a scripted gamepad that plays the commands written to that file ([input_script.cpp](mac-app/input_script.cpp)). This game's menus ignore presses shorter than about a quarter of a second.

## Install and run

Sign the libraries in `local/build-ios/cass.app/Frameworks` first. Embed a development profile for `org.cassrecomp.ios` and sign the app with matching entitlements. Install the signed app on the provisioned device. Use Finder file sharing to put the disc in the app's Documents folder as `Captain America Super Soldier.iso`. Preserve the spaces.

## Controls, HUD and settings

Use a gamepad or the touch controls. Press Start at the title, choose a save slot, then New Game. The opening scene plays to its end and cannot be skipped. The overlay includes a movable control layout, Fit and Fill modes, frame rate, memory and thermal status.

In Settings, **Background shader compilation** takes effect after fully closing and reopening the game. It defaults to off. Turning it on can reduce pauses when new effects appear, but some draws still have to wait and effects can briefly look wrong. Both modes prebuild recorded pipelines at launch.

## Performance

On the iPhone Duo, in Xenith, a session of 7.7 minutes from the title into the prologue held 59.8 to 60.1 FPS in 86 of 91 windows of 300 frames. The lowest window measured 57.9 FPS, the longest frame took 163 ms, and 5 of about 27,000 frames took longer than 50 ms, while new shaders were built. The GPU was 17–33% busy in the menus and up to 91% in play, at heat 0 and 1, with at most 1.2 GB in use. Xenith built the 314 bundled pipelines in 2.1 seconds before the title. That session recorded 58 more pipelines, which build 2 bundles (372 in all).

In the game's own app the first launch built the 314 bundled pipelines in 2.4 seconds. The title and menus then ran at 58.6 to 60.0 FPS in every window, using 560–650 MB. After 30 seconds in another app the renderer resumed, and the next full windows measured 60.0 FPS.

On an Apple Silicon Mac, muted, the game presents at 60 frames per second. In a 26-minute session (title, menus, the opening scene and about 20 minutes of scripted play in the prologue), 295 of 302 windows of 300 frames measured 59.9 to 60.1 FPS. The lowest measured 57.3 FPS, the longest frame took 184 ms and the GPU was 7–37% busy at heat 0.

## Technical notes

The [manifest](cass_manifest.toml) maps the register save and restore routines (`setjmp` at `0x8267E020`, `longjmp` at `0x8267DD00`), declares two shared function tails and translates `vexptefp` exactly. [game_fixes.cpp](game_fixes.cpp) holds the one hook into the game's code.

### Shared function tails

Two short pieces of code, at `0x82216DA0` and `0x82226688`, are the common ends of several functions, which jump into them with a plain branch. The translator reported both as unresolved branch targets. The manifest declares each as a function of `0x78` bytes. Both read only the registers their callers set up.

### Waiting for the GPU

The Direct3D library in the game checks whether the GPU has reached a fence with `sub_823E2698` and calls it again at once while the answer is "not yet". On the Mac the render thread spun a whole core at 99–100% in the menus. The hook yields to other threads for the first millisecond of a wait and then sleeps 0.1 ms between checks. The render thread then used 19% of a core at the title, at the same frame rate.

### Shader compilation

The app merges bundled recordings into its cache and displays **Preparing shaders** while Metal builds stored pipelines. A previously unseen shader can pause the game on first use. On macOS the store is under `~/Library/Caches/rexgpu-xenos-metal/shaders/shareable/`. Use [the merge tool](tools/merge_shader_store.py) with only this title's recordings. Keep the files private because they contain game code.

### Leaving the app

On iOS the app asks the Metal driver to finish its work and stop (`RexMetalSetPaused`) when it loses the foreground, and resumes it on return. On the Duo the log showed the GPU idle on entering the background, and 60.0 FPS after 30 seconds away. On the Mac the scripted gamepad makes the same call: pauses of 5 s, 0.2 s, 0.1 s and 45 s each reported the GPU idle, and play went on at 60.0 FPS afterwards.

### Runtime patches

| Patch | Purpose |
| --- | --- |
| [0001](runtime-patches/0001-darwin-vm-region.patch) | Memory region queries on Darwin |
| [0002](runtime-patches/0002-ios-runtime-build.patch) | Build the runtime libraries for iPhoneOS |
| [0003](runtime-patches/0003-ios-metal-presentation.patch) | Present through the UIKit window's Metal layer |
| [0004](runtime-patches/0004-ios-guest-memory.patch) | Guest memory backing on iOS |
| [0005](runtime-patches/0005-stream-large-disc-images.patch) | Read large disc images in chunks when a whole-file mapping fails |
| [0006](runtime-patches/0006-ios-gpu-timing.patch) | GPU timing for the HUD |
| [0007](runtime-patches/0007-sdl-display-pixel-density.patch) | Selectable output pixel density |
| [0008](runtime-patches/0008-integer-resolve-destinations.patch) | Correct integer-format render-target copies |
| [0009](runtime-patches/0009-readback-size-limit.patch) | `gpu.xenos.readback_resolve_max_kb` |
| [0010](runtime-patches/0010-idle-yield-sleep.patch) | Idle workers sleep instead of spinning |
| [0011](runtime-patches/0011-guest-memory-uploads-at-submission-start.patch) | `gpu.vulkan.upload_guest_memory_at_submission_start` |
| [0012](runtime-patches/0012-pause-gpu-while-inactive.patch) | Stop GPU work while the app is not active |
| [0013](runtime-patches/0013-resolve-to-texture.patch) | `gpu.xenos.resolve_to_texture` |
| [0014](runtime-patches/0014-no-placeholder-pipelines.patch) | No render-thread stalls for shader compilation |
| [0015](runtime-patches/0015-reset-gpu-ring-on-initialization.patch) | Reset both GPU ring positions when a ring is initialized again |
| [0016](runtime-patches/0016-memexport-readback-changed-words.patch) | Copy back only the words a shader export changed |
| [0017](runtime-patches/0017-stream-large-packages.patch) | Read large STFS packages in chunks when a whole-file mapping fails |

Patches 0008, 0009 and 0011–0016 apply to the Vulkan fallback. On Metal, the app calls `RexMetalSetPaused` when it loses foreground access.

## Repository layout

| Path | Contents |
| --- | --- |
| `ios-app/`, `ios-cpu/` | UIKit host, controls, audio and CPU build |
| `mac-app/` | Windowed test host and scripted SDL gamepad |
| `metal-driver/` | Renderer adapter, patches and build scripts |
| `tools/`, `templates/` | Disc verification, shader merging and registration template |
| `local/` | Ignored private build files |

## Repository layout

| Path | Contents |
| --- | --- |
| `ios-app/`, `ios-cpu/` | UIKit host, controls, audio and CPU build |
| `mac-app/` | Windowed test host and scripted SDL gamepad |
| `metal-driver/` | Renderer adapter, patches and build scripts |
| `tools/`, `templates/` | Disc verification, shader merging and registration template |
| `local/` | Ignored private build files |

## License

The runtime patches and registration template retain the [ReXGlue license](third-party/ReXGlue-LICENSE). The driver headers mirror XeniOS and Xenia interfaces and retain their [license notice](third-party/XeniOS-LICENSE). The game and its assets belong to their respective owners.
