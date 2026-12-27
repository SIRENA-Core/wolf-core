<div align="center">

# wolf-core

**可嵌入的 C++20 WOLF RPG 兼容运行时核心库**

[![CI](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml/badge.svg)](https://github.com/SIRENA-Core/wolf-core/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/SIRENA-Core/wolf-core)](https://github.com/SIRENA-Core/wolf-core/releases)
[![License](https://img.shields.io/badge/License-Apache--2.0-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](CMakeLists.txt)
[![CMake](https://img.shields.io/badge/CMake-3.22%2B-064F8C.svg)](CMakeLists.txt)

**简体中文** · [English](README_EN.md) · [日本語](README_JA.md)

</div>

---

`wolf-core` 是一个平台无关、可嵌入的 **C++20 WOLF RPG 兼容运行时核心**。桌面预览器与 Android 运行时宿主共享同一套事件虚拟机、地图渲染逻辑、输入语义与 60 Hz 逻辑时钟。核心静态库 `wolf_core` 不依赖 Android、JNI、SDL 或 Tyranor Next，可独立构建与集成。

> Android 玩家或宿主开发者请前往 **[Tyranor-Next-WOLF](https://github.com/SIRENA-Core/Tyranor-Next-WOLF)**（通过 Git 子模块锁定本仓库提交，单独构建本仓库无需检出 Android 工程）。

## 架构概览

```mermaid
flowchart TB
    subgraph Hosts["上层宿主与工具 (Hosts & Tools)"]
        direction LR
        Preview["wolf-preview\nWindows SDL3 桌面预览器"]
        Android["Tyranor-Next-WOLF\nAndroid JNI / TYN 模块"]
        CLI["wolf-probe / wolf-vm-test\n无头探针与自动化回归"]
    end

    subgraph API["公共 C++20 宿主接口 (Public Headers)"]
        direction LR
        H1["wolf.hpp\n封包 · 数据加载 · 标题 · 存档"]
        H2["world.hpp\n事件 VM · 输入 · 逻辑时钟"]
        H3["map_scene.hpp\n镜头 · 瓦片/角色合成 · 滤镜"]
        H4["audio.hpp\nPCM 解码 · 纯 C++ MIDI 合成"]
    end

    subgraph Core["wolf_core 静态库 (Zero Platform UI Dependency)"]
        direction LR
        Archive["封包与数据解析\nData.wolf (DX v3–v5 / v8)\n散装 Data / Database / MPS"]
        VM["事件解释器\n地图/公共事件 · 并行任务\n变量/字符串 · 战斗与菜单"]
        Scene["地图与表现层\n自动瓦片 · 碰撞与寻路\n图片/文本排版 · 窗口九宫格"]
        Save["隔离存档\n实验性 .wcs 槽位\nFormat 3 .sav 信封编解码"]
    end

    Preview --> API
    Android --> API
    CLI --> API
    API --> Core
```

## 构建产物一览

| 目标 | 类型 | 说明 |
| --- | --- | --- |
| `wolf_core` | CMake 静态库 | 平台无关的核心运行时，接入规范见 [宿主接入 API](docs/host-api.md) |
| `wolf-preview` | 可执行程序 | Windows SDL3 桌面预览器，支持交互游玩与 `--smoke-test` |
| `wolf-probe` | 可执行程序 | 只读解析散装目录或 `Data.wolf` 封包及启动事件，输出结构化 JSON |
| `wolf-vm-test` | 可执行程序 | 事件解释、移动碰撞、输入语义与存档回环回归测试 |

## 快速构建

### 1. 仅构建核心静态库（跨平台）

环境要求：**CMake 3.22+**、支持 **C / C++20** 的编译器（MSVC / GCC / Clang）。首次配置会自动拉取并校验 LZ4。

```sh
cmake -S . -B build/core -DWOLF_PREVIEW=OFF -DWOLF_PROBE=OFF
cmake --build build/core --config Release
```

### 2. 构建全部目标（Windows）

在 Windows 上安装 Visual Studio（含「使用 C++ 的桌面开发」工作负载）与 CMake 后，可一键构建全部目标：

```powershell
.\build.ps1

# 将路径替换为本地持有的 WOLF RPG Editor 官方样例或合法游戏目录
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE
.\build\Release\wolf-probe.exe $env:WOLF_SAMPLE --startup
```

- 桌面工具支持散装游戏目录或受支持的 `Data.wolf` 封包。
- 所有第三方依赖版本与 SHA-256 校验值均固定在 [CMakeLists.txt](CMakeLists.txt)。
- **离线构建**：在 `build/downloads/` 下预先放置对应的 `lz4.zip`、`json.zip`、`sdl.zip`、`ttf.zip`、`stb.zip` 和 `dr_libs.zip` 即可跳过联网下载。
- 在非 Windows 平台构建 `wolf-preview` 时，需由系统自行提供 SDL3 与 SDL3_ttf。

## 核心 SDK 发布

推送 `v<主版本>.<次版本>.<修订号>` 标签时，[Release 工作流](.github/workflows/release.yml) 会自动编译 Windows x64 MSVC Release 静态库，并发布 `wolf-core-windows-x64.zip` 与对应的 `.sha256` 校验文件：

- `include/`：核心公共头文件（`wolf.hpp`、`world.hpp`、`map_scene.hpp`）
- `lib/`：`wolf_core.lib`、`wolf_lz4.lib`（链接时需同时引入两者）
- 根目录及 `licenses/`：完整开源协议与第三方声明

其他平台或架构建议直接通过 CMake 从源码构建。Android 宿主通过 Git 子模块固定提交哈希，不依赖核心发布标签。

## 验证与测试

自动化测试使用 **Python 3.11+** 与 **uv**。基础回归针对 **WOLF RPG Editor 官方 3.739 样例（`WolfSample`）**，可选环境变量用于扩展本地持有的兼容封包样本；缺少某项样本时省略对应变量即可，测试输出会明确区分 `PASS` 与 `SKIP`。

```powershell
$env:WOLF_PROBE = (Resolve-Path .\build\Release\wolf-probe.exe).Path
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'

# 可选：指向本地持有的 2.x 封包样本以运行扩展解析测试
# $env:WOLF_ARCHIVE = 'D:\Games\ArchiveSample\Data.wolf'

uv run --frozen python -m unittest discover -s tests -v
.\build\Release\wolf-vm-test.exe $env:WOLF_SAMPLE
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE --smoke-test
```

## 兼容范围与边界

- **已验证能力**：覆盖官方 3.739 散装样例及多类 WOLF 2.x / 3.x 工程（含 DX v3–v5、v8 封包与散装数据）的标题流程、地图移动、八方向与碰撞、对白与排版、公共与并行事件、基础战斗与存读流程。不同引擎版本与自定义脚本的画面、音效还原度仍存在差异。
- **存档机制**：桌面预览器将实验性 `.wcs` 存档隔离写入 SDL 用户数据目录下的 `saves/`；完整兼容原版 `.sav` 进度互读仍在推进中。无头测试与回放默认使用内存槽位。
- **版权与素材声明**：本仓库**不包含任何受版权保护的游戏数据、字体或商业素材**。请使用者自行准备合法持有的游戏目录，并在隔离目录中进行测试以保护原始数据。

## 文档与许可

- [宿主接入 API](docs/host-api.md) · [兼容矩阵](docs/compatibility-matrix.md) · [运行细节与探针示例](docs/runtime-notes.md) · [长期目标与验收记录](docs/compatibility-goal.md)
- [更新记录](CHANGELOG.md) · [Apache-2.0 许可证](LICENSE) · [第三方声明](NOTICE.md) · [依赖与参考来源](THIRD_PARTY_NOTICES.md)
