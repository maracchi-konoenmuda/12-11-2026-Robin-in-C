# Robin Live — Universal Cross-Platform Edition

A standalone, zero-engine, pure-C11 real-time 3D viewer for **Robin** that runs on **every platform and every GPU**—from discrete desktop NVIDIA/AMD/Intel Arc cards down to Intel/AMD integrated GPUs, Apple Silicon, Android, iOS, Linux, and Huawei HarmonyOS (Maleoon GPUs).

---

## Supported Platforms & GPUs

| Platform | Architecture | Graphics Backend | Distribution |
| :--- | :--- | :--- | :--- |
| **Web (Universal)** | Any (WASM) | WebGL2 (adapts to D3D12 / Metal / Vulkan / GLES) | **GitHub Pages (`github.io`)** — works on iOS, Android, HarmonyOS, macOS, Windows, Linux, iPadOS |
| **Windows 10/11** | x86-64 (no FMA3 required) & ARM64 | OpenGL 3.3 Core (static SDL2) | Standalone `robin_live.exe` (zero DLLs) |
| **macOS** | Universal (Apple Silicon ARM64 + Intel x64) | OpenGL 3.3 Core (SDL2) | `RobinLive.app` bundle |
| **Linux** | x86-64 & ARM64 | OpenGL 3.3 Core / GLES 3.0 (SDL2) | Native `robin_live` binary |
| **Android & HarmonyOS 2–4** | ARM64 | OpenGL ES 3.0 (SDL2 + Touch) | APK or Web PWA |
| **HarmonyOS NEXT (5+)** | ARM64 (Huawei Maleoon) | WebGL2 (Huawei Browser PWA) | Web PWA (`github.io`) |
| **iOS / iPadOS** | ARM64 | WebGL2 (Safari PWA — Add to Home Screen) | Web PWA (`github.io`) |

### Adaptive GPU Tiers (Auto-Detected at Startup)
Instead of hardcoding 8x MSAA on `RGBA16F`, `renderer/gpu_profile.h` probes your GPU's real hardware limits (`GL_VENDOR`, `GL_RENDERER`, `GL_MAX_SAMPLES`, `GL_MAX_TEXTURE_SIZE`, `EXT_color_buffer_float`) and picks the right tier automatically (switchable live via HUD or `F5`–`F8`):

| Tier | Target GPUs | MSAA | HDR Target | Shadow Map | Shadow Taps | Film Filter |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| **Ultra** | NVIDIA RTX/GTX, AMD RX, Intel Arc | 4x–8x | `R11F_G11F_B10F` / `RGBA16F` | 4096² | 16+16 | 5×5 EEVEE Gaussian |
| **High** | Apple M1/M2/M3/M4, Intel Iris Xe, AMD 680M/780M | 4x | `R11F_G11F_B10F` / `RGBA16F` | 2048² | 16+16 | 3×3 EEVEE Gaussian |
| **Medium** | Intel UHD, AMD Vega iGPU, flagship Adreno/Mali/Maleoon | 2x | `R11F_G11F_B10F` / `RGBA8` | 1024² | 8+8 | 3×3 EEVEE Gaussian |
| **Low** | Older integrated GPUs, budget mobile, software fallback | Off | `RGBA8` | 512² | 4+4 | 1×1 sRGB OETF |

---

## Project Layout

- **`core/`** — 100% portable C11 engine (zero OS/GPU dependencies): `body`, `motion*`, `skirt_touch`, `pupil`, `geom` (CPU normals/tangents/outline shell/camera), `live_app` (controls & state machine).
- **`renderer/`** — Adaptive GPU profiler (`gpu_profile.h`), universal GLSL 300 es / 330 core shaders (`shaders/robin_gl_shaders.h`), and OpenGL 3.3 / GLES 3.0 / WebGL2 renderer (`draw_gl.c`).
- **`web/`** — Emscripten WebAssembly + WebGL2 viewer (`main_web.c`, `index.html`, `app.js`, `style.css`, `manifest.webmanifest`) with touch controls, mobile HUD, and WebP textures (121.75 MiB → **3.85 MiB**).
- **`native/`** — Unified SDL2 native host (`main_sdl2.c` + `CMakeLists.txt`) targeting Windows (static zero-DLL SDL2), macOS Universal, Linux x64/ARM64, and Android/HarmonyOS 2–4.
- **`tools/`** — `convert_assets.py` (`.rtex` → WebP + `manifest.json` with bit-for-bit lossless verification on all data maps).
- **`.github/workflows/`** — Automated GitHub Pages (`deploy-pages.yml`) and multi-OS native release builds (`release-native.yml`).

---

## Building Native (`robin_live`)

```bash
# Windows (fetches & statically links SDL2 by default -> zero DLLs)
cmake -S native -B build && cmake --build build --config Release

# macOS / Linux (uses system SDL2 via find_package/pkg-config, or pass -DROBIN_FETCH_SDL2=ON)
cmake -S native -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

## Deploying to GitHub Pages (`github.io`)

1. Initialize a GitHub repo from `robin_universal/` and push to `main`:
   ```bash
   cd robin_universal
   git init -b main
   git add .
   git commit -m "Initial Robin Universal release"
   gh repo create robin-live --public --source=. --push
   ```
2. In your GitHub repo settings: **Settings → Pages → Build and deployment → Source: GitHub Actions**.
3. The `.github/workflows/deploy-pages.yml` workflow will automatically install Emscripten, compile `robin.wasm` + `robin.js`, and publish your live viewer to:
   `https://<your-username>.github.io/robin-live/`
4. To trigger native builds for **Windows x64, macOS Universal, and Linux (x64/ARM64)**, push a tag (e.g. `git tag v1.0.0 && git push --tags`) or run **Actions → Build & Release Native Binaries**.

---

## Controls

- **Mouse / Touch**: Left drag (or 1-finger drag) = Orbit · Wheel (or 2-finger pinch) = Zoom · Right/Middle drag (or 2-finger drag) = Pan · Double-tap = Cycle camera preset
- **Camera**: `F1` Full · `F2` Waist · `F3` Face · `F4` Behind · `R`/`0`/`Home` Reset · `T` Follow Head
- **Moods**: `1` Calm · `2` Warm · `3` Cheerful · `4` Serious · `5` Urgent · `6` Concerned · `7` Surprised
- **Gestures**: `Left`/`Right` Select · `Enter`/`G` Play (2s) · `Shift+Enter` Hold · `U` Release · `I` Idle · `X`/`Backspace` Interrupt
- **Face & Switches**: `L` Look at camera · `F` Cycle face pose · `B` Blink · `A` Auto blinks · `M` Mouth vowels · `H`/`J` Skirt hand/forearm · `K`/`O` Eye squash/glance · `Space`/`P` Pause
- **GPU Quality (Native)**: `F5` Ultra · `F6` High · `F7` Medium · `F8` Low
