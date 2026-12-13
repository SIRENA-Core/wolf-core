# WOLF RPG Core

跨平台的 C++20 WOLF RPG 运行时核心。这个仓库不依赖 Android、Tyranor Next 或任何特定启动器，可以被桌面预览器、Android 宿主和其他平台适配层复用。

当前验证样本是 WOLF RPG Editor 3.739 官方样例，以及《狂父》WOLF RPG 2.10 的 `Data.wolf`。已经支持散装目录中的部分地图、图块、角色、事件、变量、数据库、公共事件、选项、商店和音效流程。

`WolfArchive` 已能只读识别 DX v3/v4/v5 的 WOLF RPG 2.00-2.10 封包，解析目录树、解密文件表、读取未压缩或 DX LZ 压缩文件，并安全解包到指定缓存目录。CP932 文件名在 Windows 上转换为 UTF-8；无法转换的名字使用稳定的十六进制占位名。Android 宿主提供 CP932 文件名解码和 GBK 文本解码回调。WOLF RPG 2.20+ 的 DX6/DX8 变体、战斗和存读档仍在开发中。

## 构建桌面工具

Windows 需要 Visual Studio C++ 工作负载、CMake、Python 3.11+ 和 uv。

```powershell
.\build.ps1
$env:WOLF_SAMPLE = 'D:\Games\WOLF_RPG_Editor3'
.\build\Release\wolf-preview.exe "$env:WOLF_SAMPLE"
```

核心构建目标包括：

- wolf_core，地图、世界状态、事件虚拟机、数据库和效果逻辑
- wolf-preview，SDL3 桌面预览器
- wolf-probe，只读游戏目录检查工具
- wolf-vm-test，事件虚拟机测试程序

只构建核心库时可以关闭桌面工具和检查器：

```powershell
cmake -S . -B build/core -DWOLF_PREVIEW=OFF -DWOLF_PROBE=OFF
cmake --build build/core --config Release
```

## 目录

```text
native/                  当前 C++ 实现和桌面宿主
tests/                   C++、Python 和官方样例回归
build.ps1                Windows 构建入口
```

Android JNI 和 Tyranor Next 启动协议属于独立的 wolf-runtime-android 仓库。

## 资源与兼容范围

运行时直接读取用户提供的游戏目录，仓库不包含游戏素材、存档或商业游戏资源。遇到 Data.wolf 时，`wolf-probe GAME --archive` 会报告封包模式、目录/文件数量、样例路径，并实际读取 `BasicData/Game.dat`（如果存在）。直接传入 `Data.wolf` 也可以：

```powershell
.\build\Release\wolf-probe.exe 'E:\game\rpgmaker\丝绮拉工作室汉化合集\151002+狂父+v2.01\Data.wolf' --archive
```

Python 原生回归测试可通过 `WOLF_ARCHIVE` 指向真实封包后启用。

## 许可证

第三方 LZ4、SDL3、SDL_ttf、stb_vorbis 和 nlohmann/json 按各自许可证使用。项目许可证和完整 NOTICE 需要在首次公开发布前补齐。
