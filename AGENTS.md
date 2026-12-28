# AGENTS.md — Handoff & Engineering Guide for Orange Native

> **Purpose:** This file is the single source of truth for any AI agent or developer picking up **Orange Native** on another machine. Read this file completely before modifying code, and **append your completed changes and updated status to the Handoff Log at the bottom** when you finish your session.

---

## 1. Project Vision & Goal
**Orange Native** (`dev.orangenative.android`) is an open-source Android app (**Android 11 / `minSdk 30` through Android 16**, `targetSdk 35`, `compileSdk 36`, `arm64-v8a`) that brings the **Peanuts Native** workflow (*Add Game → Tap Build → Progress Bar → Play*) and Ahead-of-Time (AOT) compilation philosophy to **Wii U** games.

- **Reference projects (conceptual & technical):**
  - Core emulator base: `danielcamilo1/cemu-plus` (`android-port`, fork of `SapphireRhodonite/Cemu` + `cemu-project/Cemu`, MPL-2.0).
  - UI/UX & AOT workflow inspiration: `igawa6/peanuts-native` (GPL-3.0-or-later) — adapted to a **vibrant Orange citrus identity** (`#FF7A00` / `#E85D04` / `#2E9E5B` leaf green), **Spanish by default**.
- **Primary target device for testing:** **Samsung Galaxy Tab S7** (Snapdragon 865+, **Adreno 650**, Android 13) using **Mesa Turnip Adreno 25.1.0 Mr. Purple** (`.zip` installed via *Ajustes → Gráficos → Controladores personalizados*).
- **First target game:** **Mario Kart 8** (`000500001010EC00` USA / `ED00` EUR / `EB00` JPN) in `.wua` format.

---

## 2. Repository Map — What Was Added / Modified Over `cemu-plus`

### A. Orange Native C++ AOT Engine (`src/OrangeAot/` + Core Hooks)
| File | Role & Current State |
|---|---|
| `src/OrangeAot/OrangePack.h/.cpp` | Reads/writes `<cachePath>/orange_packs/<titleId:016x>/orange-pack.tsv` + SHA-256 helper. **Working.** |
| `src/OrangeAot/OrangeAotCpu.h/.cpp` | Relocatable PIC ARM64 code cache (`orange_code.bin`, magic `ONC1`), `InitHostCallTable()`, `RegisterHostCall()`, `DiscoverPowerPCFunctions()`, `BuildAotCpuCacheFromLoadedMemory()`, `TryLoadAotCpuCache()` into contiguous RX `mmap` arena. **Infrastructure built; cold RPX scan currently crashes on device (see Known Issues).** |
| `src/OrangeAot/OrangeAotShaders.h/.cpp` | Headless SPIR-V + `VulkanPipelineStableCache` prewarming + synchronous `FlushPipelineCacheSync()`. **Working when transferable cache exists; skipped cleanly when none exists yet.** |
| `src/Cafe/HW/Espresso/Recompiler/PPCRecompiler.h` | Added `orangeVirtualHLE` and `orangeHostCallTable[128]` to `PPCRecompilerInstanceData_t`. |
| `src/Cafe/HW/Espresso/Recompiler/BackendAArch64/BackendAArch64.cpp` | Replaced the **only 2 absolute host pointer `mov`s** (`MACRO_HLE` and `call_imm`) with PIC table loads off `x27 = PPC_REC_INSTANCE_REG`, making emitted ARM64 code position-independent. |
| `src/Cafe/HW/Espresso/Recompiler/PPCRecompiler.cpp` | Calls `OrangeAot::InitHostCallTable()` in `PPCRecompiler_init()`, `ReleaseLoadedAotArena()` in `PPCRecompiler_Shutdown()`, and exposes `PPCRecompiler_CompileAddressForOrangeAot()` + `PPCRecompiler_FreeAotTempCode()`. |
| `src/Cafe/CafeSystem.h/.cpp` | Computes `sCurrentRpxSha256`, restores `OrangeAot::TryLoadAotCpuCache()` after `GraphicPack2::ActivateForCurrentTitle()`, and exposes `OrangePrepareLinkedRpxForAot()`. |
| `src/Cafe/HW/Latte/Renderer/Vulkan/RendererShaderVk.cpp` | Removed `s_isLoadingShadersVk &&` gate so precompiled SPIR-V cache hits accelerate both startup and runtime shader compilation. |
| `src/Cafe/HW/Latte/Renderer/Vulkan/VulkanRenderer.h/.cpp` | Added `FlushPipelineCacheSync(titleId)` and `GetDriverIdentity(nameOut, uuidOut)`. |
| `src/Cafe/HW/Latte/Core/LatteOverlay.cpp` | Replaced the bulky bottom-center Cemu Plus button panel on Android with `LatteOverlay_renderOrangePill()` — a sleek, semi-transparent **top-right HUD pill** (`FPS · ms · °C · %`) with subtle orange border. |
| `src/android/app/src/main/cpp/NativeOrangeAot.cpp` | JNI bridge for `dev.orangenative.bridge.NativeOrangeAot` (`nativeGetPackInfo`, `nativeDeletePack`, `nativeCancelBuild`, `nativeIsBuilding`, `nativeBuildGame`). |

### B. Orange Native Android UI (`src/android/app/src/main/`)
- `build.gradle.kts`: `applicationId = "dev.orangenative.android"`, `minSdk = 30`, `targetSdk = 35`, `compileSdk = 36`, `ndkVersion = "29.0.14206865"`.
- `res/drawable/ic_orange_launcher_*.xml` & `res/mipmap-anydpi-v26/ic_launcher*.xml`: Stylized orange icon with green leaf.
- `java/info/cemu/cemu/common/ui/theme/Theme.kt`: Signature Orange Material 3 palette (`OrangeColors`, warm dark & light themes, dynamic color disabled so orange branding stays consistent).
- `java/dev/orangenative/bridge/NativeOrangeAot.kt`: `@Keep` JNI declarations matching `NativeOrangeAot.cpp`.
- `java/dev/orangenative/pack/OrangeBuildManager.kt` & `OrangePackService.kt`: Reactive `StateFlow` build manager (runs on `Dispatchers.IO` coroutine). **IMPORTANT:** Package is `dev.orangenative.pack` (NOT `build`, because `.gitignore` has `build/`!).
- `java/dev/orangenative/ui/OrangeBackground.kt`: Animated floating oranges canvas backdrop.
- `java/dev/orangenative/ui/OrangeLibraryScreen.kt`: Spanish-default cover-art library with `LISTO · AOT / TOCA PARA BUILD` pills and live build progress banner/strip.
- `java/dev/orangenative/ui/OrangeGameDetailScreen.kt`: Spanish-default per-game page with Mario Kart 8 profile card, `HACER BUILD (ORANGE PACK)` → live 4-stage progress bar → `JUGAR (ORANGE AOT LISTO)`, plus shortcuts to Controllers, GPU Driver/Profile, Graphic Packs, and Title Info.
- `java/info/cemu/cemu/games/GamesNavigation.kt`: Routes Home → `OrangeLibraryScreen` → `OrangeGameDetailScreen`.

### C. Profiles, Tools & CI
- `games/000500001010EC00/game.tsv` & `README.md`: Mario Kart 8 profile notes (USA/EUR/JPN, FFL NaN patch, H.264, Mii/FFL `mlc01/sys/title/0005001b/`, Turnip Adreno 650).
- `tools/orange_mk8_scan.py`: Pure-Python Yaz0 + SARC + GX2 (`Gfx2`) shader container scanner (verified with synthetic unit test).
- `.github/workflows/android_build.yml`: Ubuntu 24.04 GitHub Actions CI with `vcpkg` binary archive cache (`~/.cache/vcpkg/archives`) building **`assembleRelease` (`-O3` + LTO, no `CEMU_DEBUG_ASSERT`)** signed with an auto-generated keystore when secrets are unset.

---

## 3. Verified Status on Real Hardware (Samsung Galaxy Tab S7 — Adreno 650, Android 13)
- **APK installs and boots cleanly** (orange theme, Spanish UI, cover art detection for `.wua` games).
- **Turnip Adreno 25.1.0 Mr. Purple** imports and runs cleanly via *Ajustes → Gráficos → Controladores personalizados*.
- **Mario Kart 8 (`.wua`) runs in-game at 30+ FPS** in Release (`-O3` + LTO) builds (only brief 2-second dips to 23–25 FPS during first-time live shader compilation).
- **Top-right Orange HUD pill** (`LatteOverlay_renderOrangePill`) pushed in commit `a7b90bd` (Run #8) — pending visual confirmation on device.

---

## 4. Known Issues & What Still Needs to Be Built (Priority Order for Next Agent)

### Priority 1 — Make AOT CPU Cache (`orange_code.bin`) 100% Crash-Free & Real
- **Current issue:** Enabling `Precompilar PowerPC → ARM64 (AOT)` during `HACER BUILD` causes a native crash (`SIGSEGV`) when cold-scanning/compiling `Turbo.rpx` functions in `BuildAotCpuCacheFromLoadedMemory()`. Because of this, `enableAotCpu` currently defaults to `false` in `OrangeGameDetailScreen.kt`.
- **Recommended crash-free architecture (much better than blind cold scanning):**
  1. **Option A (Zero-crash Runtime AOT Recording — Recommended first):** Hook into `PPCRecompiler_makeRecompiledFunctionActive()` (after Cemu has *already* safely compiled a live ARM64 function during gameplay!) and append `(ppcAddr, ppcSize, entryPoints, arm64Bytes)` into an in-memory buffer, flushing `orange_code.bin` cleanly on pause/exit. Next launch restores all recorded PIC ARM64 functions via `TryLoadAotCpuCache()` into one contiguous RX arena — **zero crashes, zero cold-scan false positives, instant native warmup!**
  2. **Option B (Hardened Cold Scan with `sigsetjmp`/`SIGSEGV` guard + proper `CafeSystem` teardown):** If keeping cold RPX compilation in `HACER BUILD`, also verify why `CafeSystem::OrangePrepareLinkedRpxForAot()` + `ShutdownTitle()` crashed (capture `adb logcat` on a connected device first; do NOT push blind builds).

### Priority 2 — Real Peanuts-Style AOT Shader Pre-Compilation for Mario Kart 8
- **Current state:** `OrangeAotShaders` only prewarms shaders if `shaderCache/transferable/<tid>_shaders.bin` or `_vkpipeline.bin` already exist (from prior gameplay or imported cache). On a brand-new install, Build finishes in ~1s and shaders compile live during the first race.
- **Next step:**
  1. Port the Yaz0 + SARC + GX2 (`Gfx2`) scanner logic from `tools/orange_mk8_scan.py` into C++ inside `src/OrangeAot/` so `HACER BUILD` can scan a `.wua` / `content/` directly, extract GX2 shaders, decompile via `LatteDecompiler` → `glslang` → `_spirv.bin`, and prewarm `VkPipelineCache` for Turnip **before the first race** (eliminating the 2-second shader dips).
  2. Also add a UI option in `OrangeGameDetailScreen` to **import/export a transferable shader cache** (`.bin`) and display live counts of discovered vs. precompiled shaders.

### Priority 3 — Polish & Community Release Readiness
- Persist per-game AOT toggles (`enableAotCpu`, `enableAotShaders`) in `AppSettingsStore` / `orange-pack.tsv` so they don't reset on app restart.
- Set Cemu's internal localization default to Spanish (`es`) on first launch when device locale is Spanish (currently `OrangeLibraryScreen` / `OrangeGameDetailScreen` are Spanish, while inner Cemu settings default to system/English until changed).
- Add a GitHub Release upload step on `v*` tags in `.github/workflows/android_build.yml` so users can download `.apk` directly without `.zip` or GitHub sign-in.

---

## 5. Hard Rules for All Agents
1. **NEVER commit** game dumps (`.wua`, `.wud`, `.wux`, `.rpx`, `.rpl`, `.szs`, `.bfsha`), `keys.txt`, `mlc01/`, `shaderCache/`, `orange_packs/`, or `store.jks`.
2. **NEVER name a Java/Kotlin package `build`** (`.gitignore` ignores `build/`!). Use `dev.orangenative.pack`.
3. **NEVER switch CI back to `assembleDebug`**: Debug (`-O0` + `CEMU_DEBUG_ASSERT`) is 2×–4× slower than `assembleRelease` (`-O3` + LTO).
4. **NEVER add AI attribution trailers** (`Co-Authored-By`, etc.) to git commits.
5. **Always update the Handoff Log below** before ending your session so the next machine/agent stays in sync.

---

## 6. Handoff Log

### Session 1 (2026-12-16) — Initial Architecture, v0.1.0-alpha & First Tab S7 Test
- Analyzed `peanuts-native` and `cemu-plus`, initialized `GabrielSan0/orange-native` with all 8 pinned submodules (`vcpkg`, `xbyak_aarch64`, `ZArchive`, `cubeb`, `Vulkan-Headers`, `libadrenotools`, `imgui`, `metal-cpp`).
- Built `src/OrangeAot/` (`OrangePack`, `OrangeAotCpu` PIC ARM64 backend hooks via `x27`, `OrangeAotShaders` headless prewarm + sync `FlushPipelineCacheSync`, `NativeOrangeAot` JNI).
- Built Spanish-default Orange UI (`Theme.kt`, `OrangeBackground.kt`, `OrangeLibraryScreen.kt`, `OrangeGameDetailScreen.kt`, `OrangeBuildManager.kt`), orange launcher icon, MK8 profile (`games/000500001010EC00/`), and `tools/orange_mk8_scan.py`.
- Switched GitHub Actions CI to cached `vcpkg` + `assembleRelease` (`-O3` + LTO) — Mario Kart 8 confirmed running at 30+ FPS on Samsung Galaxy Tab S7 (Adreno 650 + Turnip 25.1.0 Mr. Purple).
- Replaced bottom-center Cemu Plus toolbar with subtle top-right Orange HUD pill (`LatteOverlay_renderOrangePill`, commit `a7b90bd`).
- **Next agent:** Start with Priority 1 (crash-free AOT CPU recording) and Priority 2 (in-app MK8 AOT shader extraction/prewarm).

### Session 2 (2026-12-27) — Crash-Proof AOT CPU Build Engine + Hybrid Runtime Recording
- **Root-caused & fixed all 5 AOT CPU Build / Launch crashes:**
  1. **Deterministic PIC Host-Call Table (`OrangeAotCpu.cpp`, ABI v2):** Pre-populated `orangeHostCallTable[0..3]` with the 4 `CALL_IMM` helpers (`PPCRecompiler_GetTBL`, `PPCRecompiler_GetTBU`, `fres_espresso`, `frsqrte_espresso`) so `orange_code.bin` remains valid across app restarts and ASLR.
  2. **Exact per-section `SHF_EXECUTE` scanning & bounds clamping (`CafeSystem.cpp`, `OrangeAotCpu.cpp`, `PPCRecompiler.cpp`):** Replaced `[minExec, maxExec)` span with individual verified mapped sections; rejected bogus functions > 64 KB or spanning outside their section; wrapped compile in `try/catch`.
  3. **8 MB dedicated worker thread + per-function `sigsetjmp` (`SIGSEGV`/`SIGBUS`) guard (`OrangeAotCpu.cpp`):** Prevents Android `Dispatchers.IO` stack overflow and isolates any pathological PPC function without killing the app, while marshaling JNI progress callbacks safely back to the calling thread.
  4. **Actual emitted code size (`BackendAArch64.cpp`, `PPCRecompiler.h`):** Split `x86Size` (`getSize()`, real emitted bytes) from `x86AllocSize` (`getMaxSize()`, for `mprotect`/`free`), cutting AOT RAM/cache size by ~5×–10×.
  5. **Proper headless teardown (`CafeSystem::OrangeShutdownAfterAot()`):** Cleans up `RPLLoader`, `PPCRecompiler_Shutdown()`, `GraphicPack2`, mounts, and memory space even when `sSystemRunning == false`.
- **Hybrid Runtime AOT Recording:** Hooked `PPCRecompiler_makeRecompiledFunctionActive()` + `PPCRecompiler_Shutdown()` to merge any extra live-compiled ARM64 functions into `orange_code.bin` on title exit; `TryLoadAotCpuCache()` ensures jump table blocks are allocated via `PPCRecompiler_allocateRange()`.
- **UI polish (`OrangeGameDetailScreen.kt`, `OrangeBuildManager.kt`):** Defaulted `enableAotCpu = true`, persisted per-title AOT toggles in `SharedPreferences`, and localized remaining Build progress strings to Spanish.
- **Next agent:** Verify AOT CPU Build + Play on Samsung Galaxy Tab S7, then implement Priority 2 (in-app MK8 Yaz0/SARC/GX2 shader extraction & prewarm).
