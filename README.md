# Persona 3 Dual

A Nintendo DS demake of **Persona 3**, developed in C++. Based on the **Persona 3** series of games and inspired by the **Persona 3 Dual** online joke.
> Want to help? Join the [Discord!](https://discord.gg/CQnkc5gS6a) Any help, big or small, would be greatly appreciated!

![Stars](https://img.shields.io/github/stars/p3d-project/persona-3-dual?style=flat-square&color=gold)
![Forks](https://img.shields.io/github/forks/p3d-project/persona-3-dual?style=flat-square&color=blue)
![Last Commit](https://img.shields.io/github/last-commit/p3d-project/persona-3-dual?style=flat-square&color=green)
![License](https://img.shields.io/badge/license-CC_BY--NC--SA_4.0-red)

![C++](https://img.shields.io/badge/C++-%2300599C.svg?logo=c%2B%2B&logoColor=white)
![Python](https://img.shields.io/badge/python-3670A0?logo=python&logoColor=white)
![Platform](https://img.shields.io/badge/platform-NDS%20%7C%20PC%20%7C%20Web-red?style=flat-square)
![Engine](https://img.shields.io/badge/engine-Aegis%20Engine%20(BlocksDS%20%2B%20SDL3)-blue)

[![Discord](https://img.shields.io/discord/1498850477545357482?label=Discord&logo=discord&style=flat-square&color=5865F2)](https://discord.gg/CQnkc5gS6a)

[![TheP3DProject YouTube Channel](https://github.com/user-attachments/assets/7f05b858-06bc-420c-b3f6-cd7b5681b514)](https://www.youtube.com/@TheP3DProject)

---

## Installing the Game
See [Installing the Game](https://docs.p3dual.com/guides/install-game/) for details

---

## Building & Running

Persona 3 Dual uses **CMake Presets** and the **Aegis Engine** compile-time HAL (`NDS`, `NULL`, `SDL3`) to build for **Nintendo DS**, **Desktop PC** (Windows, Linux, macOS), and **Web (Emscripten / WebGL 2.0)** using the exact same `data/` directory.

### Build Presets

| Preset | Target Platform | Where to Run | Output |
| --- | --- | --- | --- |
| `default` / `release` | Nintendo DS (Release + `sdcard.img`) | Docker / Dev Container (BlocksDS) | `persona-3-dual.nds`, `sdcard.img` |
| `debug` | Nintendo DS (Debug + `sdcard.img`) | Docker / Dev Container (BlocksDS) | `persona-3-dual.nds`, `sdcard.img` |
| `host-assets` | Asset & FlatBuffers Pipeline (`build-assets`) | Docker / Dev Container | Compiled binaries & media under `data/` |
| `host-debug` | Game Unit Tests (`test-host`) | Docker or Native Host | `out/build/host-debug/tests/p3d_tests` |
| `aegis-engine-host-debug` | Engine Unit Tests (`test-aegis-engine-host`) | Docker or Native Host | `out/build/aegis-host-debug/.../aegis_engine_test` |
| `pc-debug` / `pc-release` | Native PC (SDL3 + OpenGL 3.3) | Native Host or Docker | `out/build/pc-debug/persona-3-dual-pc` (`.exe` on Windows) |
| `pc-windows-x86_64` | Windows x86_64 (MinGW-w64 + SDL3) | Docker / Dev Container | `out/build/pc-windows-x86_64/persona-3-dual-pc.exe` |
| `pc-linux-x86_64` / `pc-linux-arm64` | Linux x86_64 / ARM64 (SDL3) | Docker / Dev Container | `out/build/pc-linux-*/persona-3-dual-pc` |
| `pc-macos-universal` | macOS Universal2 (Apple Silicon + Intel) | Native macOS / CI (`macos-latest`) | `out/build/pc-macos-universal/persona-3-dual-pc` |
| `web-release` / `web-debug` | Web (Emscripten + SDL3 + WebGL 2.0) | Docker / Dev Container | `out/build/web-release/index.html` (+ `.js`, `.wasm`, `.data`) |

> **Dev Container & macOS Note:** The Dev Container ([Dockerfile](Dockerfile)) includes BlocksDS (Nintendo DS), Linux/Windows cross-compilers, and Emscripten (Web). If you pull updates to `Dockerfile`, run **Dev Containers: Rebuild Container** in VS Code. Because Apple's `MacOSX.sdk` cannot be redistributed in Linux Docker images, build **macOS** natively on macOS (or via GitHub Actions `macos-latest`).

---

### Building & Launching by Platform

Make sure your compiled `data/` directory exists (generated via `cmake --preset host-assets && cmake --build --preset build-assets` or a prior NDS build). CMake automatically fetches and builds **SDL3** via `FetchContent` if not already installed.

#### 1. Desktop PC (Windows, Linux, macOS)
```bash
# macOS / Linux (native)
cmake --preset pc-debug
cmake --build --preset pc-debug --parallel
./out/build/pc-debug/persona-3-dual-pc --data ./data

# Windows (PowerShell — MSVC multi-config generators use --config Debug/Release; Ninja/MinGW output directly under the build dir)
cmake --preset pc-debug
cmake --build --preset pc-debug --config Debug --parallel
.\out\build\pc-debug\Debug\persona-3-dual-pc.exe --data .\data
# (for Release on MSVC: cmake --preset pc-release && cmake --build --preset pc-release --config Release --parallel)

# Cross-compile Windows .exe or Linux binaries inside the Dev Container / Docker
cmake --preset pc-windows-x86_64 && cmake --build --preset pc-windows-x86_64 --parallel
cmake --preset pc-linux-x86_64   && cmake --build --preset pc-linux-x86_64 --parallel
cmake --preset pc-linux-arm64    && cmake --build --preset pc-linux-arm64 --parallel
```

#### 2. Web (Emscripten / WebGL 2.0 — Demos & Live PR Previews)
```bash
# Inside Dev Container / Docker (with $EMSDK active)
cmake --preset web-release
cmake --build --preset web-release --parallel

# Launch locally in your browser
python3 -m http.server 8080 --directory out/build/web-release
# Open http://localhost:8080/
```
> **Live Web Previews:** Pull Requests from this repository, `workflow_dispatch` runs, and pushes to `main` automatically build the WebAssembly bundle and deploy it to GitHub Pages via `actions/upload-pages-artifact` + `actions/deploy-pages` (with a sticky preview link posted on PRs). Make sure **Settings → Pages → Source** is set to **GitHub Actions**.

#### 3. Nintendo DS & Host Unit Tests (Docker / Dev Container)
```bash
# Nintendo DS ROM + sdcard.img (Debug or Release)
cmake --preset debug
cmake --build --preset debug --parallel

# Host unit tests
cmake --preset host-debug && cmake --build --preset build-host-tests --parallel && ctest --preset test-host
```

### Controls (PC / Web / Gamepad)

| Action | Keyboard | Gamepad | Touch |
| --- | --- | --- | --- |
| D-Pad | Arrow Keys or `W` / `J` / `K` / `L` | D-Pad | — |
| A (Confirm) | `Z` or `Space` | East (A) | — |
| B (Cancel) | `X`, `Backspace`, or `Esc` | South (B) | — |
| X (Pause Menu) | `S` | North (X) | — |
| Y | `A` | West (Y) | — |
| L / R (Camera) | `Q` / `E` | L / R Shoulders | — |
| Start / Select | `Enter` or `P` / `Tab` | Start / Select | — |
| Touchscreen | Left-click & drag on bottom screen | — | Tap & drag on bottom half |

---

## Roadmap
- See the [Project Board](https://github.com/orgs/p3d-project/projects/1) for current progress and open issues.
- See the [Roadmap](https://docs.p3dual.com/roadmap/) document for progress on Milestones

---

![Alt](https://repobeats.axiom.co/api/embed/7e6123f89c4c8a46b04e80b52694693203c2cf9d.svg "Repobeats analytics image")

---
## Legal
> Disclaimer: This section is inspired by the [FEMC Reloaded project](https://github.com/MadMax1960/Femc-Reloaded-Project)

**TLDR**: This is a fan project and is not affiliated with or endorsed by Atlus or Sega. We (the team & the project) will not accept any monetary donations or funding for this project, nor will we make money from this project. We (the team & the project) do not enable, condone, or endorse piracy.

### Intellectual Property & Copyright
This game is a labor of love created to celebrate Persona 3 and share our collective creativity within the fan community, not to infringe on the rights of the original creators.

- **ⓒ Atlus ⓒ Sega. All Rights Reserved.** A large number of game assets, including but not limited to 3D models, 2D artwork, music, sound effects, character designs, logos, and the Persona trademark, are the exclusive intellectual property of Atlus and Sega (or their respective copyright holders).
- **Not for Sale**: This project does not, and will never, go up for sale. Nothing monetary is being sought from it.

### Codebase License
While the game assets belong to their respective copyright holders, the custom source code written for this game engine is licensed under the Creative Commons **Attribution-NonCommercial-ShareAlike 4.0 International License (CC BY-NC-SA 4.0).**

The open-source license applied to this codebase **does not** extend to any copyrighted assets or intellectual property owned by Atlus or Sega. For the engine code itself, the license means:

- **Attribution (BY)**: You must give appropriate credit, provide a link to the license, and indicate if changes were made. You may do so in any reasonable manner, but not in any way that suggests the licensor endorses you or your use.
- **NonCommercial (NC)**: You may not utilize this codebase for commercial purposes.
- **ShareAlike (SA)**: If you remix, transform, or build upon the engine code, you must distribute your contributions under the same license as the original.

### Libraries
**[BlocksDS](https://blocksds.skylyrac.net/)**
-  Copyright © 2023-2026 Authors of BlocksDS
- Licensed under the CC BY-SA 4.0 License

**[Aegis Engine](https://github.com/p3d-project/aegis-engine)**
- Copyright © 2026 The P3D Project
- Licensed under the CC BY-NC-SA 4.0 License
