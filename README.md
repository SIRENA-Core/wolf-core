# WOLF RPG Core

跨平台的 C++20 WOLF RPG 运行时核心。这个仓库不依赖 Android、Tyranor Next 或任何特定启动器，可以被桌面预览器、Android 宿主和其他平台适配层复用。

当前验证样本包括 WOLF RPG Editor 3.739 官方样例、《狂父》WOLF RPG 2.10 和《LiEat》英文 1.06。已支持部分地图、图块、角色、事件、变量、数据库、公共事件、选项和音效流程。官方样例的商店快捷界面仅用于显式任务调试，正常运行时按游戏自己的公共事件执行。通用商店兼容性尚未验收。

`WolfArchive` 已能只读识别 DX v3/v4/v5 的 WOLF RPG 2.00-2.10 封包，解析目录树、解密文件表、读取未压缩或 DX LZ 压缩文件，并安全解包到指定缓存目录。CP932 文件名在 Windows 上转换为 UTF-8；无法转换的名字使用稳定的十六进制占位名。Android 宿主提供 CP932 文件名解码和 GBK 文本解码回调。WOLF RPG 2.20+ 的 DX6/DX8 变体、战斗和存读档仍在开发中。

## 兼容性目标与当前边界

[长期目标与验收矩阵](docs/compatibility-goal.md) 定义了跨版本、跨平台验证路线；[宿主接入 API](docs/host-api.md)、[版本化兼容矩阵](docs/compatibility-matrix.md) 与 [第三方依赖及许可清单](THIRD_PARTY_NOTICES.md) 记录了当前接口与验证状态。

官方 3.739 样例从标题进入地图 2 后，已能通过游戏公共事件完成一次战斗，结算 100 金钱并恢复行走。核心按标准显示模式计算 Sys119，解析文字图片的字号、描边、字距、对齐和定位。桌面与 Android 共用布局数据。行内混排、字体还原和专业版自定义倍率尚未完整支持。

地图事件可用 240 临时改写图块通行和显示属性，切换地图后还原。并行事件可用 105 关闭前台对白。两条指令的测试范围见验收矩阵。

前台事件执行 174 后，宿主消费 `title_requested` 并调用 `std::move(world).restart_title()`。新解释器重新运行标题页，保留存档目录、内存槽和本次会话的存读次数。175 仍请求退出。并行事件可用 220 保存，暂不支持并行读档和并行返回标题。

《LiEat》英文 1.06 的标题自动页通过公共事件显示选项，另一并行地图页按光标变量切换图片。核心支持标题和游戏地图的并行页独立等待、选择后继续原调用栈、全黑标题的即时转场准备，以及 PNG 和 JPEG 事件图片。其他画面的转场捕获仍待实现。Windows 测试时将 `WOLF_LIEAT` 指向该版本的 `Data.wolf`，可检查标题、序章首段对白和退出。MuMu 固定回放可到地图 5 自由移动，桌面输入回放已到地图 6。影片逐帧还原和完整流程待验证。

事件 173 可暂时消除当前或指定地图事件。角色和图块按指令时长淡出，消除期间不再触发或挡路。跨图后重新进入会恢复，WCS 存档会保留本地图已消除的事件编号。角色图按固定格尺寸读取，余下的右侧和底部像素不参与分帧。并行页目前可移动本图事件，其他地图转移、交互式消息和选项仍保留诊断。

2.10 已在 Android 回放到二层东边走廊的乌鸦存档点。支持阻挡接触、半格调查范围、部分按键控制、镜头平移与回位、角色振动、临时图像、斜向移动、图片分帧与色调插值。强制路线可给目标事件的局部变量赋常量。事件页条件左侧的局部变量按所在事件解析。交互或切图后的自动页可连续触发，每次激活只执行一次。支持变量指定数据库表号、公共事件省略尾部参数、屏幕闪烁与无声像偏移的 Ogg 音效淡入。地图并行页、重复自动事件、动态碰撞及镜头速度仍需对照原版。

启动时从系统数据库表 7 读取地图编号和坐标，从表 0 解析路径。启动预览支持旧版 C1 和新版 C4 系统表、部分 Game.dat 分辨率、自动事件页、数值条件、局部变量、图片锚点、选择项颜色与雾效参数。当前仍要求入口地图上有带图片和选项的自动事件。标题等待期间会按帧运行条件并行和常驻公共事件，按脚本设置初始光标和菜单位置。对于调用公共事件的标题分支，选择后保留原始事件栈、变量和计时，继续运行并行事件、延迟图片与按键等待。片头中的地图转移保留公共事件栈，返回后可启动目标地图的首个有效自动页。正常模式下，桌面和 Android 的直接转移、退出及公共事件分支都由解释器执行。静态转移预览只留给任务调试和旧版场景测试。桌面 SDL 仍显示调试面板，普通游玩已关闭 Ctrl 单击定位。

指令 220、221、222 支持按游戏目录隔离的实验性 WCS v1 存档。SDL 使用 SDL_GetPrefPath 下的 saves，Android 使用模块私有 files/wolf-saves。槽名不直接组成文件路径。命令行测试、探针和任务调试只用内存槽。已覆盖位置、部分角色状态、全局和局部变量、字符串、画面色调与可变数据库。载入时重选地图自动页，尚未恢复所有角色路线、临时图块、画面和音轨。不能与原版 .sav 互读，不修改游戏目录。

地图读取支持旧版和新版图块表，以及由 Game.dat 指定的图块尺寸、方向数和角色图帧数。主角与地图事件有独立的移动路线，可并发执行转身、等待、原地跳跃、换图、设置透明度、整格和半格移动，再按指令等待汇合。强制移动预先检查基本碰撞，尚未还原动态阻挡与完整队列。支持矩形图块替换、相邻自动图块重算、部分九宫格窗口、文字图片前缀描边和字号。对白记录首行头像编号、居中标记、文字起点和字号。支持并行事件使用标题地图地形、变量窗口皮肤、图片位置插值、旋转和乘算。窗口与字体仍需逐帧对照。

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

Windows 下也可直接传入散装游戏目录或 2.10 封包。桌面工具将封包展开到独立的临时目录，正常退出时清理。旧版非 UTF-8 文本当前按 CP932 回退，混合编码的汉化文本仍需对照。

~~~powershell
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE --startup
.\build\Release\wolf-preview.exe $env:WOLF_ARCHIVE --startup-test
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE '--choice=0,200,300,650,700,900,1100,1150:10'
.\build\Release\wolf-preview.exe $env:WOLF_ARCHIVE --choice-test=0
.\build\Release\wolf-preview.exe $env:WOLF_ARCHIVE '--choice-test=0,confirm'
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE '--choice-test=0,play'
.\build\Release\wolf-preview.exe $env:WOLF_ARCHIVE '--choice-test=0,play=248Z'
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE '--choice=1,15,20:2,25,30:8,35,40:10,45,50:11'
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE '--choice=0,1150:10,1700,1710:10,2050,2060:10'
.\build\Release\wolf-probe.exe $env:WOLF_SAMPLE '--choice=0,2,20,50,60:10,70:10,80:10,90:10,120,130:10'
~~~

选择探针使用从零开始的选项编号，后续参数为相对确认时刻的逻辑帧，可附 WOLF 按键值，例如上面在第 1150 帧输入确认。探针按顺序执行中间帧，记录图层、透明度、按键等待和音频指令。转移后报告实际地图、图块检查、半格坐标、朝向、跳跃高度、对白状态和画面色调。桌面分支测试使用隐藏窗口和虚拟音频设备，先推进 1500 帧。附加 confirm 时在脚本等待按键的位置确认，切图后推进 900 帧，在地图第 550 帧确认第一句对白，检查第二句对白。

附加 play 时，每 30 帧检查一次脚本按键等待和对白，输入确认，前台事件结束后尝试向相邻格移动。play=KEYS 则从首次自由行动开始按指定序列操作。2、4、6、8 分别表示下、左、右、上，Z 表示确认，点号表示等待。每个字符推进 160 毫秒。真实样本调查和往返回放见 tests/test_native.py。

启动报告包括数据库与公共事件计数、入口、分辨率、菜单、声音指令和仍未执行的操作码。启动冒烟测试用隐藏窗口和虚拟音频设备验证解码与入队。支持 0x8F 原始公共事件与 0x93 压缩公共事件，保留触发类型、条件和指令。启动报告中的 deferred 是入口自动事件暂未执行的指令，parallel_issues 单独列出暂停的并行事件、从零开始的原指令索引、操作码和参数。两项都为空仍需实测分支。音频支持 Ogg 与 MP3 的 BGM、BGS 循环流和线性淡入淡出，以及 Ogg 短音效和片头长音效流。自定义循环点和 MP3 音效未完成。桌面预览器用 dr_mp3 解码 MP3，版本及 SHA-256 固定在 CMakeLists.txt，离线缓存名为 `build/downloads/dr_libs.zip`。

Python 原生回归测试可通过 `WOLF_ARCHIVE` 指向真实封包后启用。

## 许可证

第三方 LZ4、SDL3、SDL_ttf、stb_vorbis 和 nlohmann/json 按各自许可证使用。项目许可证和完整 NOTICE 需要在首次公开发布前补齐。
