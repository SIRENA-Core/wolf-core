# wolf-core

可嵌入的 C++20 WOLF RPG 兼容运行时。桌面播放器和 Android 宿主共用事件解释器、地图、输入语义和游戏时钟。核心库不依赖 Android、JNI、SDL 或 Tyranor Next。

| 入口 | 用途 |
| --- | --- |
| `wolf_core` | CMake 静态库，见[宿主接入 API](docs/host-api.md) |
| `wolf-preview` | Windows SDL3 桌面预览器 |
| `wolf-probe` | 只读检查目录、封包及启动事件，输出 JSON |
| `wolf-vm-test` | 事件、移动、输入与存档回归 |
| 状态 | 开发中 · [兼容矩阵](docs/compatibility-matrix.md) · [更新记录](CHANGELOG.md) |
| 许可 | [Apache-2.0](LICENSE) · [第三方声明](NOTICE.md) |

Android 用户请使用 **Tyranor-Next-WOLF** 仓库的 APK。该宿主用 Git 子模块锁定核心版本。单独构建本仓库无需检出 Android 项目。

## 构建

只需要核心库时，准备 CMake 3.22+、C 和 C++20 编译器。首次配置会下载并校验 LZ4。

```sh
cmake -S . -B build/core -DWOLF_PREVIEW=OFF -DWOLF_PROBE=OFF
cmake --build build/core --config Release
```

Windows 上安装 Visual Studio 的 C++ 桌面开发工作负载和 CMake 后，可一次构建全部目标。将示例路径换成自己持有的游戏目录。

```powershell
.\build.ps1
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE
.\build\Release\wolf-probe.exe $env:WOLF_SAMPLE --startup
```

桌面工具接受散装目录或支持的 `Data.wolf`。依赖版本及 SHA-256 固定在 [CMakeLists.txt](CMakeLists.txt)。离线构建可在 `build/downloads/` 放入对应的 `lz4.zip`、`json.zip`、`sdl.zip`、`ttf.zip`、`stb.zip` 和 `dr_libs.zip`。非 Windows 平台构建预览器需自行提供 SDL3 和 SDL3_ttf。

## 发布核心库

推送独立的 `v主版本.次版本.修订号` 标签时，[发布工作流](.github/workflows/release.yml) 构建 Windows x64 的 MSVC Release 静态库，发布 `wolf-core-windows-x64.zip` 及 SHA-256。包内有三个公共头文件、`wolf_core.lib`、`wolf_lz4.lib` 和许可文本。使用该包时需同时链接两个库，其他平台建议用 CMake 从源码构建。Android 模块按子模块提交构建，不依赖核心发布标签。

## 验证

Python 3.11+ 和 uv 用于测试。以下样本变量仅适用于官方 3.739 样例、《狂父》汉化 v2.01 和 LiEat 英文 1.06。缺少某个样本时可以省略对应变量，按测试输出区分通过和跳过。

```powershell
$env:WOLF_PROBE = (Resolve-Path .\build\Release\wolf-probe.exe).Path
$env:WOLF_SAMPLE = 'D:\Games\WolfSample'
$env:WOLF_ARCHIVE = 'D:\Games\MadFather201\Data.wolf'
$env:WOLF_LIEAT = 'D:\Games\LiEat106\Data.wolf'
uv run --frozen python -m unittest discover -s tests -v
.\build\Release\wolf-vm-test.exe $env:WOLF_SAMPLE
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE --smoke-test
```

## 兼容范围

- 已验证部分 2.x 封包和 3.739 散装样例的标题、地图、移动、对白、公共事件、战斗及存读流程。格式支持、画面与声音还原程度随版本和路线而异。
- 桌面预览器将实验性 `.wcs` 存档放在 SDL 用户数据目录下的 `saves/`。完整的原版 `.sav` 进度互读仍未完成。任务调试和命令行测试使用内存槽。
- 游戏、字体和存档由使用者自行提供。请在隔离目录验证，并保留原始数据。

[运行细节与探针示例](docs/runtime-notes.md) · [长期目标与验收记录](docs/compatibility-goal.md) · [依赖与参考来源](THIRD_PARTY_NOTICES.md)
