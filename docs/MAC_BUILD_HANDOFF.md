# Building the shared library on a Mac: handoff

Written 2026-12-11 on the Windows machine, for whoever picks this up on the
Mac (a person or an agent).  The goal: ContraptionFabricator (CF) loads the
Kimodo library in-process on macOS, iOS and Android and behaves as it does
on Windows.  The full plan and its history are in
[`SHARED_LIBRARY_PLAN.md`](SHARED_LIBRARY_PLAN.md); this note is the short
road through it, with what changed since the plan's Mac steps were written.

## Where things stand

| Target | Built | Run | Built on |
| --- | --- | --- | --- |
| Windows (`kimodo.dll`, Vulkan) | yes | yes, in CF | Windows |
| Linux (`libkimodo.so`, Vulkan) | yes | CPU only, in WSL | Windows (WSL) or Linux |
| Android (`libkimodo.so`, Vulkan) | yes | not yet on a device | Windows, Linux or a Mac |
| macOS (`libkimodo.dylib`, Metal) | yes (2026-12-11) | yes, the smoke check on Metal and CPU | a Mac |
| iOS (`kimodo.xcframework`, Metal) | yes (2026-12-11) | not yet: needs an app | a Mac with Xcode |

The macOS and iOS code, CMake and scripts were written without a Mac: they
pass a syntax check against ggml's real `ggml-metal.h`, `bash -n` and
`shellcheck`, and nothing more.  The first build on the Mac is the first
build.  Expect to fix something.  The plan names the likely places: ggml's
Metal build under Ninja for iOS, and the exported-symbols list
(`src/kimodo.exports`).

The library is at **C API ABI 4** (commit `4ee0644`): `kimodo_gpu_info.type`
says discrete or integrated, and `KIMODO_GPU_AUTO` (what
`kimodo_runtime_options_init` sets) resolves to the first discrete GPU,
else GPU 0.  CF on Windows uses this; the Mac build gets the same API.

## The repository

- `origin` is `https://github.com/Digital-Contraption-Labs/kimodo.cpp`, the
  organization's fork.  Push here.
- `upstream` is `https://github.com/localai-org/kimodo.cpp`, the original.
  Do not push to it.  On a fresh clone add it with
  `git remote add upstream https://github.com/localai-org/kimodo.cpp.git`.

Fresh clone:

```sh
git clone --recursive https://github.com/Digital-Contraption-Labs/kimodo.cpp.git
cd kimodo.cpp
```

Existing clone:

```sh
git pull
git submodule update --init --recursive
```

**The `ggml` submodule is patched by the configure.**  CMake applies
`patches/ggml/*.patch` to the submodule's working tree when it configures
(skipping a patch already applied, stopping on one that no longer applies).
`.gitmodules` sets `ignore = dirty` for `ggml`, so `git status` stays clean
about those edits but still shows a change of the pinned commit;
`git -C ggml status` and `git -C ggml diff` show the patches applied.  A
change to ggml belongs in a new patch in `patches/ggml/`, not in a commit
inside the submodule: hand edits there are hidden from the top-level
`git status` too.  The one patch today,
`0001-vulkan-a-device-the-driver-refuses-is-not-kept`, touches only the
Vulkan backend: it changes nothing on Metal, and it matters on Android.  If
a later pull moves the ggml pin and `git submodule update` refuses because
of the local change, run `git -C ggml checkout -- .`, update, and
configure again.

## Prerequisites

- macOS on Apple Silicon.  The library is arm64 only and needs macOS 13.3
  or later; an Intel Mac can build it but not load it.
- Xcode's command line tools (`xcode-select --install`) for macOS, and
  full Xcode (App Store, then
  `sudo xcode-select -s /Applications/Xcode.app`, plus the iOS platform
  under Xcode > Settings > Platforms) for iOS.
- CMake 3.25 or later, Ninja and Git: `brew install cmake ninja`.
- Python 3 with `huggingface_hub` for the weights:
  `python3 -m pip install huggingface_hub`.
- For Android only: the NDK **27.2.12479018** (CF's version) in
  `~/Library/Android/sdk/ndk/27.2.12479018`, or `ANDROID_NDK_HOME`, and
  `glslc` (the Vulkan SDK's, or the NDK's shader-tools one).

Each build script checks its own prerequisites first and names what
installs a missing one.

## Weights

The weights are not in git (`*.gguf` is ignored).  The packaging step copies
them from the repository root: motion models in `models/`, the text encoder
and `tokenizer.gguf` beside them.  The Windows machine has this set, which
is what to fetch on the Mac to match it (about 11.5 GB):

```sh
python3 scripts/download_gguf_weights.py --output . \
    --model soma-seed-v1.1 --model soma-rp-v1.1 --model g1-rp-v1
```

That brings `models/kimodo-soma-seed-v1.1-f32.gguf` (required by the
packaging), `models/kimodo-soma-rp-v1.1-f32.gguf`,
`models/kimodo-g1-rp-v1-f32.gguf`, and `Llama-3-Kimodo-Q8_0.gguf` (8.1 GB;
`q8_0` is the default `--text-quantization`) with `tokenizer.gguf`.  The
iOS and Android packages leave the text encoder out: no phone holds it
beside an app.  They take prompt embeddings made elsewhere: see Android
below.

## macOS

```sh
scripts/build/build_library_macos.sh
```

This configures the `macos-release` preset, builds the library, checks it,
packages it in `dist/kimodo-macos`, and loads it.  Expect:

- `libkimodo.dylib exports 29 kimodo_* functions and nothing else`
- a `libkimodo.dylib loads ...` line naming only `/usr/lib` libraries and
  `/System/Library/Frameworks` (Metal, Foundation, Accelerate among them)
- `Packaged ...`
- `abi 4 (header 4)`
- `library 0.1.0 (commit ...): CPU + Metal, post-processing yes`
- `GPU 0: <the Mac's GPU> (discrete), <free> of <total> GiB free`
- `GPU 0 is the library's choice`
- `ok`

Then the generation check it prints last:

```sh
dist/kimodo-macos/tools/kimodo-capi-smoke --library dist/kimodo-macos/lib/libkimodo.dylib \
    --data dist/kimodo-macos/weights --frames 90 --steps 20 --keyframe --embedding --log
```

With a text encoder other than Q8_0 in the weights, add `--text-name
Llama-3-Kimodo-Q4_K.gguf` (or whichever is there).  Expect the GPU lines
again, `[kimodo info] text encoder: all 32 layers resident ...` on a Mac with
16 GB or more (on 8 GB its layers stream in 8 at a time), a `clip:` line, keyframe lines
ending `hips 0.0 mm from the target ... worst joint 0.0 degrees off` for the
post-processed clip, `struct and JSON constraints give the same clip`, an
`embedding:` line, and `ok`.  Run it again with `--cpu` added and compare:
Metal compiles ggml's shaders with fast math, so its clip will differ from
the CPU's (and from Vulkan's on Windows).  How much has never been measured,
so record it.

`--debug` builds a debug library; `--no-weights` repackages without copying
the weights again.

## iOS

```sh
scripts/build/build_library_ios.sh
```

This builds the device slice and the Apple Silicon simulator slice
(arm64, iOS 16.4 and later), joins them into
`dist/kimodo-ios/lib/kimodo.xcframework`, and prints
`Joining the frameworks ...`, `kimodo exports 29 kimodo_* functions and
nothing else`, the frameworks it loads, and `Packaged ...`.  Running it
needs an app: CF embeds and signs the framework; the script does not sign
it.

Two values are placeholders waiting for CF's own: the deployment target
(16.4, in the `ios-*` presets) and the framework's bundle identifier
(`org.kimodo-cpp.kimodo`, the CMake cache variable
`KIMODO_FRAMEWORK_IDENTIFIER`).

## Android

The Android package can be built here as well as on Windows:

```sh
scripts/build/build_library_android.sh
```

It produces `dist/kimodo-android`: `lib/arm64-v8a/libkimodo.so` (API 29,
`c++_static`, 16 KB-aligned), its unstripped copy in `symbols/` for crash
reports, the motion models, and an ARM build of the smoke tool with the
`adb` commands to run it on a device (printed at the end).  To carry a
prompt across, run the smoke tool on a desktop with `--save-embedding`, and
on the device with `--no-text --embedding-file`.  Android runs on Vulkan, so
the ggml patch above applies there: a GPU the driver refuses is reported by
`kimodo_open` instead of crashing the process.

## Into CF

```sh
scripts/build/stage_to_cf.sh --cf <CF folder> --target macos    # or ios, android
```

The package goes to `<CF>/external/kimodo/<target>/` (made an exact copy of
the package) and the weights to `<CF>/Assets/kimodo/` (added and updated,
never deleted: CF keeps its own files there).  The script refuses a folder
without `Assets/`.  `--no-weights` copies the library only.

## Differences from Windows that CF should know

- **One GPU, labelled discrete.**  Metal drives the Mac's one GPU, index 0.
  ggml's Metal backend reports its device as `GGML_BACKEND_DEVICE_TYPE_GPU`
  (`ggml/src/ggml-metal/ggml-metal.cpp`), so `kimodo_gpu_info.type` says
  `KIMODO_GPU_DISCRETE` even though Apple Silicon shares the system's
  memory.  `KIMODO_GPU_AUTO` lands on 0 either way, so the choice is right;
  only the label is.  CF should not read memory-sharing into the type on
  Apple.  A `gpu_index` other than 0 or `KIMODO_GPU_AUTO` is an error on
  Metal.
- **No parity switches on Metal.**  The Vulkan parity environment switches
  do nothing there.
- **The ABI 4 crash fix is a Windows and Vulkan matter.**  Building with
  `/EHs` is MSVC's, and the ggml patch is in the Vulkan backend.  Metal
  needs neither.

## When it is done

Record what ran and what it printed in the Progress section of
[`SHARED_LIBRARY_PLAN.md`](SHARED_LIBRARY_PLAN.md) (steps 6 and 7), with
any failure's last 30 lines, and commit and push to `origin`.  Still open
from the plan's section 12: whether CF commits the binaries to its tree or
installs them in its setup scripts, and whether a macOS x86_64 or an Android
x86_64 slice is wanted.
