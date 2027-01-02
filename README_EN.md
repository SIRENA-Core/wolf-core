<div align="center">

# wolf-core

**Embeddable C++20 WOLF RPG Compatible Runtime Core**

[![CI](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml/badge.svg)](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/SIRENA-Core/wolf-core)](https://github.com/SIRENA-Core/wolf-core/releases)
[![License](https://img.shields.io/badge/License-AGPL--3.0-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](CMakeLists.txt)
[![CMake](https://img.shields.io/badge/CMake-3.22%2B-064F8C.svg)](CMakeLists.txt)

[简体中文](README.md) · **English** · [日本語](README_JA.md)

</div>

---

`wolf-core` is a platform-independent, embeddable **C++20 WOLF RPG compatible runtime core**. Both the desktop preview player and the Android runtime host share the same event interpreter, map composition logic, input semantics, and 60 Hz logical clock. The core static library `wolf_core` has zero dependency on Android, JNI, SDL, or Tyranor Next, and can be built and embedded standalone.

> For Android users and host integration, see **[Tyranor-Next-WOLF](https://github.com/SIRENA-Core/Tyranor-Next-WOLF)** (which pins this repository as a Git submodule; building `wolf-core` standalone does not require checking out the Android host).

## Architecture

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/architecture-light.svg">
  <img alt="wolf-core Architecture" src="docs/assets/architecture-light.svg" width="100%">
</picture>

## Build Targets

| Target | Kind | Purpose |
| --- | --- | --- |
| `wolf_core` | CMake Static Library | Platform-independent runtime core; see [Host Integration API](docs/host-api.md) |
| `wolf-preview` | Executable | Windows SDL3 desktop previewer with interactive play & `--smoke-test` |
| `wolf-probe` | Executable | Read-only inspector for loose directories, `Data.wolf` archives & startup events (JSON) |
| `wolf-vm-test` | Executable | Regression suite for events, movement/collision, input semantics & save round-trips |

## Quick Build

### 1. Core Static Library Only (Cross-Platform)

Requires **CMake 3.22+** and a **C / C++20** compiler (MSVC, GCC, or Clang). The first configure downloads and verifies LZ4 automatically.

```sh
cmake -S . -B build/core -DWOLF_PREVIEW=OFF -DWOLF_PROBE=OFF
cmake --build build/core --config Release
```

### 2. All Targets (Windows)

With Visual Studio (*Desktop development with C++* workload) and CMake installed, build everything in one step:

```powershell
.\build.ps1

# Replace with your local copy of the official WOLF RPG Editor sample or owned game folder
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE
.\build\Release\wolf-probe.exe $env:WOLF_SAMPLE --startup
```

- Desktop tools accept either a loose game directory or a supported `Data.wolf` archive.
- Third-party dependency versions and SHA-256 digests are pinned in [CMakeLists.txt](CMakeLists.txt).
- **Offline builds**: place `lz4.zip`, `json.zip`, `sdl.zip`, `ttf.zip`, `stb.zip`, and `dr_libs.zip` in `build/downloads/` to skip network fetches.
- Building `wolf-preview` on non-Windows platforms requires system-provided SDL3 and SDL3_ttf.

## Core SDK Releases

Pushing a `v<major>.<minor>.<patch>` tag triggers the [Release Workflow](.github/workflows/release.yml), which builds the Windows x64 MSVC Release static libraries and publishes `wolf-core-windows-x64.zip` with its `.sha256` checksum:

- `include/`: core public headers (`wolf.hpp`, `world.hpp`, `map_scene.hpp`)
- `lib/`: `wolf_core.lib` and `wolf_lz4.lib` (link both when consuming the SDK)
- Root & `licenses/`: full license and third-party notice files

For other platforms or architectures, build from source via CMake. The Android module tracks `wolf-core` by submodule commit rather than release tags.

## Verification & Testing

Automated tests use **Python 3.11+** and **uv**. Baseline checks target the **official WOLF RPG Editor 3.739 sample (`WolfSample`)**. Optional environment variables enable extra local archive checks; omit any variable you do not have, and test output clearly reports `PASS` vs `SKIP`.

```powershell
$env:WOLF_PROBE = (Resolve-Path .\build\Release\wolf-probe.exe).Path
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'

# Optional: point to a locally owned 2.x Data.wolf archive for extended parser checks
# $env:WOLF_ARCHIVE = 'D:\Games\ArchiveSample\Data.wolf'

uv run --frozen python -m unittest discover -s tests -v
.\build\Release\wolf-vm-test.exe $env:WOLF_SAMPLE
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE --smoke-test
```

## Screenshots

<table>
  <tr>
    <td align="center"><img src="docs/assets/screenshots/wolfsample.png" alt="WOLF RPG Editor Official Sample" width="100%"/><br/><sub>WOLF RPG Editor Official Sample (3.739)</sub></td>
    <td align="center"><img src="docs/assets/screenshots/madfather.png" alt="Mad Father" width="100%"/><br/><sub>マッドファーザー (Mad Father)</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/assets/screenshots/mermaid.png" alt="Mermaid Swamp" width="100%"/><br/><sub>人魚沼 (Mermaid Swamp)</sub></td>
    <td align="center"><img src="docs/assets/screenshots/lieat.png" alt="LiEat" width="100%"/><br/><sub>LiEat</sub></td>
  </tr>
</table>

## Compatibility Scope & Verified Titles

- **Verified Scope**: Tested across the **official WOLF RPG Editor 3.739 sample** and **55 WOLF 2.x / 3.x titles** (DX v3–v5 / v8 archives, multi-pack `Data/*.wolf`, and loose directories) covering title flows, map traversal, 8-direction movement & collision, dialogue layout, common/parallel events, turn-based combat, and save/load flows. Visual, audio, and script fidelity vary across engine versions and custom event systems.
- **Saves**: `wolf-preview` stores experimental `.wcs` saves under the SDL user data directory (`saves/`), and `wolf-core` provides structured Format 3 `.sav` import/export APIs. Headless tests use in-memory slots.
- **No Copyrighted Assets**: This repository contains **zero copyrighted game data, fonts, or commercial assets**. Bring your own legally obtained game directories and test in isolated copies to keep original data intact.

<details>
<summary><b>Click to expand verified titles (original names only)</b></summary>

| Group | Verified Original Titles |
| --- | --- |
| **Official Sample** | `WOLF RPG Editor Official Sample (3.739)` |
| **Uri Series** | `人魚沼 (Mermaid Swamp)` · `Paranoiac` · `The Crooked Man` · `The Sand Man` · `The Boogie Man` · `The Hanged Man` |
| **△○□× (Miwashiba)** | `LiEat` · `LiEat II` · `LiEat III` · `Alice Mare` · `1bitHeart` |
| **Classic Adventure / Horror** | `マッドファーザー (Mad Father)` · `MISAO` (Original / Remake) · `明美譚 (Akemi-tan)` · `親鳥の子` · `人体ソザイ` · `真夜中の人形使い` · `赤ずきんの狼` · `かみさまの心臓` · `死ンデル嬢と魔法使い` · `孤島の人魚` · `桜色ものがたり` · `女子高生と時々幽霊ちゃん` · `幻夢の女王` · `止まない雨は` · `少女と魔女` |
| **Additional Verified Titles** | `片道勇者 (One Way Heroics)` · `イキシテル` · `あだしのやしき` · `リフジン` · `追憶病院` · `ドブネズミアクターズ` · `しあわせな黒猫` · `幽霊と青年` · `じゃみじゃみ` · `かんがえるのやめよ` · `覚醒少年` · `罰` · `秘密` · `『』` · `Hash Beat Step` · `AMANI` · `Entity` · `SecreTalk` · `Natural+Complex` · `ChocolatE` |

</details>

## Documentation & Licenses

- [Host Integration API](docs/host-api.md) · [Compatibility Matrix](docs/compatibility-matrix.md) · [Runtime Notes](docs/runtime-notes.md) · [Compatibility Goal](docs/compatibility-goal.md)
- [Changelog](CHANGELOG.md) · [AGPL-3.0 License](LICENSE) · [Third-Party Notices](NOTICE.md) · [Dependencies & References](THIRD_PARTY_NOTICES.md)
