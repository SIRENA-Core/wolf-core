# WOLF RPG 通用兼容引擎长期目标

## 长期方向

把 wolf-core 做成可独立使用、可嵌入、可持续验证的 WOLF RPG 兼容运行时。玩家只需提供合法持有的原始游戏数据，就能在 Windows 和 Android 上从启动玩到通关，跨设备继续同一份进度。开发者能独立构建核心、接入新宿主、复现兼容问题并提交回归。TYN 是首个 Android 接入方。以原版的可观测行为 100% 一致为目标，公开标明已经验证的版本、游戏、路线和差异。

## 可直接粘贴的长期 /goal

~~~text
/goal 持续开发 E:\game\rpgmaker\wolf-core 和 wolf-runtime-android，交付可独立运行并可接入 TYN 的通用 C++20 WOLF RPG 兼容引擎。以同版本官方 Game.exe 为基准实现从启动、标题、事件、地图、渲染、音频、输入、战斗、存读档到结局的完整运行链路。直接读取用户提供的原始游戏数据，禁止单游戏特判、替代菜单、修改游戏或跳过未实现事件。遵循 wolf-core/docs/compatibility-goal.md，按最早可复现差异逐项补测试、实现、对照、回归。依次完成 v1 三样本验收、v2 跨版本盲测与存档互通、v3 双平台发布候选和可复现的兼容性报告。每轮继续推进能独立完成的工作，未测、失败和跳过均不得计为通过。仅在全部里程碑实测达标后完成此目标，外部发布另行授权。
~~~

## 长期验收边界

- **v1 通用运行链路**。下方三样本矩阵全部通过，保留官方程序与运行时的同输入对照。形成可在新机器复现的构建、探测和测试流程。
- **v2 跨版本兼容**。累计至少 10 款授权的独立游戏，覆盖 2.x、3.x、散装与封包、日文与中文、多种分辨率。每款达到下方第三款的盲测标准，其中至少 3 款完成正常结局。至少 2 款支持存档的游戏完成 Windows → Android → Windows 进度往返，同版本原版能读取隔离副本。新增游戏失败时先归类到格式、指令或平台行为，修复后全矩阵回归。
- **v3 发布候选**。从干净检出构建独立桌面播放器、可复用核心库和 TYN 模块。完成 MuMu x86_64 和授权 ARM64 真机验证。每个平台至少一条两小时连续游玩路线，包含多次切图、暂停恢复和读档，无阻断、崩溃、存档损坏或持续资源增长。提供构建脚本、测试入口、宿主 API 文档、依赖来源和许可证清单、版本化兼容表及已知限制，产物保留在本地。

数量和时长是本计划建议的验收门槛。达到发布候选只证明矩阵内的能力。后续按新版本和新增游戏继续扩展，持续保留旧版回归覆盖。

## v1 具体目标

在 E:\game\rpgmaker 下持续开发独立的 C++20 wolf-core 和薄宿主 wolf-runtime-android，交付一个能通过 Tyranor Next 在 MuMu 上直接运行用户提供的 WOLF RPG 游戏的通用兼容引擎。以同版本官方 Game.exe 为行为基准，追求画面、时序、音频和操作 100% 一致。按 wolf-core/docs/compatibility-goal.md 的范围和验收矩阵逐项实现、实测、修复、回归。至少覆盖 WOLF 2.10 封包《狂父》汉化 v2.01、WOLF 3.739 官方散装样例和一个独立作者的第三款游戏。前两款完成规定流程，第三款在冻结代码后盲测并通过。任何游戏都不得依赖专用代码、改包、替代菜单、预录画面、跳过事件或调试作弊。每轮从第一个可复现差异入手，保留证据并继续推进。只有全部验收项通过且没有未解释的差异才能宣布 v1 完成，不将有限样本外推为全版本全游戏兼容。

## 工作边界

- 保持两个 Git 仓库独立。核心只处理文件、状态、事件、输入语义和绘制、音频指令，桌面与 Android 共用。Android 负责平台解码、呈现、设备输入、音频输出和 TYN 启动协议。只有确有宿主协议缺口时才修改 TYN，遵守其 AGENTS.md。
- 只读游戏目录和原存档。缓存、调试输出和测试存档使用隔离目录。仅在指定的 MuMu 测试设备部署，记录 TYN、Android、ABI 和模块版本。未经授权不操作其他设备、不推送、不发布。
- 只用用户提供、官方样例或明确获准的测试数据。第三款从已有授权样本中选，优先不同作者、分辨率、语言或封包版本。缺少样本时记录缺口并推进其他工作。测试工程可用于定位，不能替代第三款游戏。
- 生产路径不按游戏名、文件名、特定变量地址组合、地图 ID、菜单文字、坐标或素材哈希分支。版本分派须有格式依据。原生参考程序只用于对照。禁止把原程序、游戏素材、解包内容、存档、字体和截图提交到代码仓库。

## 里程碑与完成条件

1. 建立基线。记录每个样本的数据版本、目录或封包结构、文本编码、逻辑分辨率、初始地图、原版按键轨迹和基准帧。提供可重复运行的探针与回归命令。
2. 实现跨版本装载。支持样本涉及的封包、散装目录、Game.dat、系统与可变数据库、地图、公共事件、资源查找及文本解码。按数据库确定入口，按条件选择事件页。损坏、截断、越界路径与过大输入要有明确失败结果。
3. 统一事件执行。标题与地图共用变量、条件、循环、等待、公共事件、自动及并行事件调度和输入处理。选择、取消、返回与转场均由指令驱动。未支持指令报告地图、事件、页、指令位置和参数，保留复现路径。
4. 还原画面与声音。覆盖样本用到的图片层、锚点、裁剪、透明度、混合、雾效、滚动、动画、字体控制符、窗口皮肤、光标、BGM、BGS 与 SE。按逻辑帧推进，支持不同分辨率、暂停恢复和音频停止。
5. 跑通玩法。补齐样本所需的地图、碰撞、调查、移动路线、对白、选择、物品、队伍、商店、战斗、存读档和结局。验证正常退出、冷启动、读档、继续游玩。存档互读另用隔离副本双向验证。
6. 集成和回归。桌面运行自动回放，Android 构建 x86_64 和 arm64-v8a 并运行 lint。MuMu 必须通过 TYN 游戏库实际启动、输入、返回和重启，单独标注直接 Activity 调试。未测 ARM64 真机不得声称真机通过。

## 验收矩阵

| 样本 | 必须完成的流程 |
| --- | --- |
| 《狂父》汉化 v2.01 | 无存档冷启动、标题动画和三项菜单、未解锁分支、新游戏、完整序章、自由移动、调查、道具、跨地图、存档、重启继续、正常流程到至少一个结局，再检查解锁后的标题 |
| 官方 3.739 样例 | 标题与退出、开场、NPC 对话、取消与嵌套选择、招募、正常战斗与获取金钱、购买和消耗物品、钥匙开门、地牢往返、存读档，全程关闭任务调试 |
| 第三款独立游戏 | 测试前写明入口和路线。冷启动、标题或直接开场、首次可操作、剧情分支、场景切换、存读档或该游戏原生进度恢复、连续游玩至少 30 分钟，无崩溃、卡死或阻断。若失败，修复通用规则并对三款重跑 |

第三款可运行样本采用 [LiEat 英文 1.06](https://vgperson.com/games/lieat.htm)。从无存档标题选新游戏，经序章到首次可操作，继续城镇交谈、调查、分支、房间切换、保存并重启读取、战斗及连续游玩。另测的 [The Crooked Man 英文 v4](https://vgperson.com/games/crookedman.htm) 使用 DX8 封包，在打开阶段明确报告版本不支持，单列为失败。

2026-12-16 回归进展

- 官方样例 3.739 从标题走到地图 2，经遇敌、确认行动和目标，回到 (10,9)，持有金钱由 0 变为 100。桌面预览和 MuMu 均复现。MuMu 另核对了第 2622 帧走到 (10,10)。此路线只覆盖一种胜利流程。
- 第 1020 帧战斗菜单曾显示控制符，敌方文字压住上层窗口。分离变量展开和纯文本处理，按[特殊文字说明](https://silversecond.com/WolfRPGEditor/Help/06specialword.html)处理文字图片的行级格式，再交给宿主按图片编号合成。第二次对照发现脚本算出的 42 像素宽度变成了 4200。按[官方版本记录](https://silversecond.com/WolfRPGEditor/old_releaselog/ReleaseLog05.html)将 Sys119 改为标准整数倍率，320×240 按双倍显示换算绝对笔位，其余默认一倍。未覆盖专业版自定义倍率、完整行内样式和原版字体。
- 按[文章显示](https://silversecond.com/WolfRPGEditor/Help/04ev_text.html)处理 105。并行事件可关闭前台对白，恢复前台栈后再继续，同帧按键不能穿透下一条对白。前台执行无效果。按[图块处理](https://silversecond.com/WolfRPGEditor/Help/04ev_chip.html)和[图块集](https://silversecond.com/WolfRPGEditor/Help/02tileset.html)处理 240，临时覆盖通行、上层、草丛、柜台和继承属性，支持重置和切图清除。草丛半透明只作用于脚下半格，跳跃时不应用。指令和标志位交叉参考 WodiLib f8d74b5 的 EventCommandCode.cs、ChangeMapChipSetting.cs 和 MapChipSettings.cs（MIT）。
- 《狂父》v2.01 地图 35、63、71、121 共四条 105 和四条 240 已在桌面隔离执行。地图 71 的属性由 15 改为 512，另测同图传送保留覆盖、切到共用图块集的另一张图后恢复原值。105 的并行关闭由合成事件验证。未通过正常剧情走到上述八个指令位置。

- 《狂父》从门厅进入 Game Over。公共事件 42 的图片移动使用旧版打包色调和延迟，公共事件 13 把渐变血条宽度设为零。核心保留零面积图形的编号和尺寸，宿主跳过绘制。旧版颜色按与屏幕色调相同的字节顺序解析，非灰色样本仍需原版对照。
- 公共事件 39 的前台指令 174 重新运行标题事件。标题选择 CONTINUE 后可读回第二槽，公共事件 47 在读档后并行写自动存档。桌面 VM 覆盖内存槽保留、变量重置和并行存读边界。MuMu 回放使用内存槽，未验证 Android 跨进程读档。指令编号和新版图片字段参照 WodiLib f8d74b5 的 EventCommandCode.cs、PictureDrawBase.cs（MIT）。

- 《LiEat》标题由 210 调用公共事件显示选项，再由并行页切换选中图片。MuMu 回放从标题进入地图 4，第 2520 帧可在地图 5 行动，第 2544 帧向左移动一格。桌面回放另到地图 6，结束位置 (0,4)，持有 22 金币。旧的 124/20/250 和 63/127/150 并行报错已从测试豁免中移除。影片效果、分支覆盖、存读档和连续游玩待验。
- 官方样例的 VM 测试从菜单保存，再创建新世界从标题继续，读回地图 1 的 (14,21)。使用 WCS 文件，仍需单独验证原版存档互通。MuMu 回放另测即时快照的恢复。
- 《狂父》地图 7 的事件 8 使用带三个零尾字段的单目标指令 121。支持这一布局，非零扩展仍会暂停。地图 7 的一张 134×238 角色图无法整除分格，现保留固定步长，丢弃边缘余像素。地图并行页和前台共用 173 的目标解析，支持当前事件和指定编号。消除后立即解除碰撞、保留淡出图像，同图传送保留消除状态；淡出期间的精确碰撞时机和同图传送仍需与官方程序核对。
- 参考 [官方临时消除示例](https://silversecond.com/WolfRPGEditor/Guide/EV_004.html)、WodiLib f8d74b5 的 EraseEvent.cs（MIT）及 wolf-rs 0d98948 的 native_actor_render.rs（MPL-2.0）。桌面端用 dr_libs dfbebc3 的 dr_mp3.h（Unlicense）解码背景音乐，用既有 stb 的 stb_image.h 解码 JPEG。

每条路线在同一游戏版本、语言、初始存档、输入和可控随机种子下对照。按游戏逻辑分辨率比较关键帧，记录像素差、帧号、选择结果、地图、坐标、变量、物品以及音频开始和停止时点。可确定的输出要求完全一致。随机或平台差异须先定位并保留证据，不得事后放宽阈值或默默跳过。不能验证的条目标记待测。

## 每轮工作与证据

- 先查 git status，阅读现有代码与回归报告。记录本轮最早差异、预期、实际与复现步骤。优先补失败用例，再改通用实现，随后跑针对性测试和跨样本回归。
- 在本地保存输入回放、原版与当前版的同帧截图、差异报告、日志和构建哈希。仓库只保留可公开的脚本、合成夹具和脱敏结果。分开统计通过、失败、跳过和未测。
- 参考 wolf-rs 的启动和事件页规则、wolfrpg-map-parser 与 WodiLib 的字段定义、WOLF 官方帮助中的系统变量行为。记录参考版本和许可证，冲突由同版本官方程序的实测结果裁定。
- 有可执行工作就继续。单次编译、打开标题、合成测试、直接调用 Activity 或仅一款游戏跑通都不足以验收。若出现确实无法自行解决的阻塞，给出最小缺失条件、已尝试方法和剩余工作。

## 本轮参考依据

- [wolf-rs 启动规则](https://github.com/mea1224/wolf-rs/blob/0d9894872164077aadc6b04816bb94ba527ef2e1/crates/wolf-ir/src/startup.rs) 和 [窗口配置](https://github.com/mea1224/wolf-rs/blob/0d9894872164077aadc6b04816bb94ba527ef2e1/crates/wolf-player/src/window_config.rs) 用于交叉核对初始地图与新版分辨率。旧版分辨率由本地样本推断，仍需更多样本验证。
- [wolfrpg-map-parser 0.6.0](https://docs.rs/crate/wolfrpg-map-parser/0.6.0/source/src/command/picture_command/) 和 [WodiLib 图片锚点](https://github.com/kameske/WodiLib/blob/f8d74b5565f38cc550b37e26b63e105c4691be2d/WodiLib/WodiLib/Event/EventCommand/Enum/PictureAnchorPosition.cs) 用于核对图片选项位和持续时间。
- [WOLF RPG 官方系统变量](https://silversecond.com/WolfRPGEditor/Help/06systemvalue.html) 用于核对选项位置、初始光标、窗口和雾效参数。雾效速度单位、画面层次和原版帧差仍待对照。

## 当前回归起点

2026-12-14 的 Windows 启动探针读取了 2.10 封包的 91 个公共事件和 4846 条指令，以及 3.739 样例的 225 个公共事件和 26865 条指令。两者通过隐藏窗口启动测试，Android 直启记录在宿主 docs/android-validation.md。尚无同输入全流程通过证据。

### 2026-12-14 冷启动与并行事件

- 2.10 封包回归首次得到第 0 项。执行等待帧内的条件并行公共事件后，Sys7 指定第 1 项 CONTINUE，位置 (310, 360)，第 2 项仍为灰色。3.739 样例维持第 0 项，位置 (160, 150)。这些结果来自脚本、探针和宿主实测。尚未用同输入的原版逐帧确认。
- 公共事件分别保存调用栈、局部变量、唤醒时间和按键等待。启动阶段只在自动事件的等待帧调度，遇到未知指令记录并暂停对应任务。已测即时范围擦除、当前地图编号、基础按键筛选、变量间接寻址、数值限幅和系统数据库读取。按键等待的恢复用合成地图事件验证，尚未验证并行任务的实时输入。
- 221 和 222 仅使用隔离的内存槽。已测命名槽和数字槽互读、空槽与字符串。进程重启不保留数据，实际存档读取、解锁和持久化仍待实现。
- 2.10 仍有角色脚下地形查询 124、带时长的范围擦除 150 未完成。3.739 仍有画面过渡 160 未完成。2.10 选上再确认后，Android 静态预览停在 210。下一步保留选择前的解释器状态，执行原始分支、声音渐变、图层消除与后续公共事件，跟踪警示图和片头。脚本中的编号与素材路径只用于测试定位。
- 字段和语义另参照 [WodiLib 事件指令](https://github.com/kameske/WodiLib/tree/f8d74b5565f38cc550b37e26b63e105c4691be2d/WodiLib/WodiLib/Event/EventCommand) 下的 KeyInputBasic.cs、SetVariable.cs，以及官方的[按键输入](https://silversecond.com/WolfRPGEditor/Help/04ev_keyinput.html)、[变量操作](https://silversecond.com/WolfRPGEditor/Help/04ev_value.html)和[变量寻址](https://silversecond.com/WolfRPGEditor/Help/06valueget.html)。

本轮只对照格式和行为。wolf-rs 使用 MPL-2.0，WodiLib 和 wolfrpg-map-parser 使用 MIT。指令语义参见[官方声音说明](https://silversecond.com/WolfRPGEditor/Help/04ev_sound.html)、[官方存档说明](https://silversecond.com/WolfRPGEditor/Help/04ev_file.html)和 [WodiLib 公共事件触发类型](https://github.com/kameske/WodiLib/blob/f8d74b5565f38cc550b37e26b63e105c4691be2d/WodiLib/WodiLib/Common/Enum/CommonEventBootType.cs)。

### 2026-12-14 标题分支恢复与片头

- 选择公共事件分支时从首个选择之前的状态继续执行，保留独立的调用栈、变量与并行任务。已测按编号和名称调用、延迟显示与清除、范围取消、图层透明度、背景声淡出、长音效和按键等待。直接转移与退出分支仍依赖旧预览。字幕控制码只做部分解析，尚未比较原版字形和颜色。
- 2.10 无磁盘存档。选择第 0 项后，探针在相对第 200 帧收到警示图，第 250 和 650 帧透明度均为 127，第 700 帧图层清除。第 900 帧开始片头并等待按键，第 1100 帧出现字幕层，第 8100 帧出现结尾文字层。以上按事件时序校验，尚未与原版同帧比对。
- 输入回归在第 1150 帧发送确认，游戏执行队列清除、图层清除和停止音效。公共事件 33 原始下标 36 的指令 130 要求切换至地图 1 的 (13, 7)。探针可读取 25×15、15 个事件，图块表 1 的文件头为 C1，当前读取器只接受新格式。3.739 样例入口地图转移的 3600 个图块通过只读属性检查。
- Windows 24 项测试通过，SDL 分支测试实际推进 1500 帧，官方样例调试冒烟通过。MuMu 上完整等待片头后确认，也停在同一转移指令。下一步处理旧版图块表与图块大小、角色数据来源以及跨地图保留解释器状态，不可通过丢弃事件栈或伪造地图推进。

### 2026-12-15 跨地图调用栈、角色路线与对白

- Windows MSVC Release 构建通过。带两个真实样本运行 29 项 unittest 全部通过，含 VM 合成用例。SDL 隐藏窗口完成 1500 帧片头和切图后 900 帧，检查两次对白。官方样例的调试冒烟覆盖 A→B→A 和地牢往返，单独记为调试结果。修正了新版指令 130 附加第六个零参数时的回归，未知非零值保留诊断。转场动画尚未还原。
- 2.10 的 C1 图块表使用 16 个自动图块槽位，3.739 使用 32 个，计入透明槽。目标地图分别核对 1125 和 3600 个图块的属性下标。公共事件内转移保留调用帧、返回值和时钟。自动页目前只调度第一个有效页。等待时长、穿透移动、原地跳跃和图片色调仍需同版本原版对照。
- 2.10 选第 0 项，第 1150 帧输入确认，进入地图 1 的 (13,7)。第 1250 帧出现灯光、遮罩和地点字幕。第 1500 帧开始路线，第 1550 帧半格坐标为 (26,13)。第 1700 帧已显示第一句，头像编号 0。第 1710 帧确认，色调在 100 帧内从 (100,100,100) 变到 (50,50,80)，第 2050 帧已显示第二句。第 2060 帧确认，地图事件 0 原指令下标 25 停在 201，目标 2。下一步是独立事件角色与主角的并发路线、方向固定、碰撞和 202 汇合等待。并行公共事件 25、38 仍有未支持指令。
- 3.739 选择探针已执行切图、转身、等待、原地跳跃和五句对白。第 60、70、80、90、130 帧确认后前台事件正常返回。并行公共事件 48 的过渡指令仍暂停。宿主的直接转移预览尚未迁移到这条路径。
- 桌面旧版文本默认 CP932，混合 GBK 尚需验证。Android 第二句仍显示调试窗口。色调只覆盖非闪烁、RGB 各分量 0 至 100 的紧凑参数，负编号图片与角色的合成层次待验证。未做原版同帧比对，本轮结果不能作为完整序章验收。

#### 对照来源

- [wolf-rpg-formats](https://github.com/djytw/wolf-rpg-formats/tree/5c70e643693e08f99bf299a2ca598f7eaa02c542) 的 tilesetdata_dat.ksy、game_dat.ksy、common.ksy（MIT），[wolftrans](https://github.com/elizagamedev/wolftrans/tree/dcf5d7625868e38597e161bf1e3f383841785de1/lib/wolfrpg) 的 filecoder.rb、database.rb（MPL-2.0），用于交叉核对旧表头、数据布局和移动速度字段。
- [WodiLib](https://github.com/kameske/WodiLib/tree/f8d74b5565f38cc550b37e26b63e105c4691be2d/WodiLib/WodiLib/Event) 的 ActionEntry.cs、CharaMoveCommandCode.cs、ChangeGraphic.cs、TransferBase.cs、NumberPlusCharaInfoType.cs 和 ChangeScreenColor.cs（MIT）用于核对指令字段。[wolf-rs 的路线实现](https://github.com/mea1224/wolf-rs/blob/0d9894872164077aadc6b04816bb94ba527ef2e1/crates/wolf-player/src/native_scene/route.rs)（MPL-2.0）用于核对转身、速度单位和原地跳跃的时序。
- 官方帮助涵盖[坐标和角色信息](https://silversecond.com/WolfRPGEditor/Help/04ev_valuenext.html)、[变量地址](https://silversecond.com/WolfRPGEditor/Help/06valueget.html)、[速度设置](https://silversecond.com/WolfRPGEditor/Help/02gamesetting.html)、[画面效果](https://silversecond.com/WolfRPGEditor/Help/04ev_effect.html)、[对白](https://silversecond.com/WolfRPGEditor/Help/04ev_text.html)与[排版控制符](https://silversecond.com/WolfRPGEditor/Help/06specialword.html)。[官方发行页](https://github.com/smokingwolf/tool_wolf_rpg_editor/releases)注明 Source code 附件为 HTML 文件。
- 后续可交叉检查 [rpg-maker-clone 的 Ruby 解释器](https://github.com/take-cheeze/rpg-maker-clone/blob/a207df4b80addbf8943ae43401d1e35e6c8b8d6d/mruby-wolf/mrblib/interpreter.rb#L1429) 对 201 的目标解析。仓库根目录未确认许可证，仅作行为对照，未引入代码。

### 2026-12-15 并发路线、自由移动和调查往返

正常启动使用选择前保留的解释器，直接转移和退出也执行原始分支。原有静态场景仍用于任务调试及旧版冒烟。普通游玩不再接受 Ctrl 单击定位。SDL 的虚拟音频设备可验证解码和播放命令，不能证明实际听感。

- 2.10 选择第 0 项。SDL 隐藏窗口在脚本等待按键或对白时每 30 帧确认一次，共 52 次。经过地图 1、2、3，主角与事件角色独立移动，儿童房自动保存一次。主角在 (10,6) 恢复可见，向下到 (10,7)。向左、上、确认后触发地图事件 2，公共事件按脚本绘制窗口 99100 和文本 99101。
- 再确认后进入对白，随后转到地图 86 的 (10,9)。原来在事件 1 下标 1 停于指令 242。现在按层写入矩形图块并更新相邻自动图块，只改内存地图。系统音乐行的音量 50、频率 0 按各字段独立取默认值，保留音量 50。返回地图 3 时支持残留相对坐标标志的图片擦除。回到 (9,7) 后可向右移动。路线由 tests/test_native.py 的 test_sdl_investigation_round_trip 重放。
- 2.10 第 1 项原先在公共事件 16 下标 2 停于 122。字符串拼接、数据库字符串追加和九宫格窗口生效后，五个手动槽均为空。按下、上、确认、取消，窗口 70002 的纵坐标依次为 70、145、70、70，空槽没有加载，取消后窗口清除。菜单标题 LORD 来自样本原文。
- 3.739 原先位置可变但画面缺少主角。公共事件 48 的 160 指定瞬间显示，接下来才是队伍计算和图像重设。探针现记录 has_hero、player_opacity 与并行任务错误。第 0 项经五句对白后，从 (15,21) 移到 (14,21)。第 2 项由指令 175 请求退出。仅支持无蒙版的瞬时显示，完整过渡待测。
- 220、221、222 使用隔离的 WCS v1。合成测试覆盖跨实例读回、单变量更新、缺失文件、损坏文件和越界槽名。用户的原版存档未读取或改写。游戏命名自动存档与编号手动槽互相独立，尚未实测游戏内手动保存、退出后续玩或原版互读。
- 2.10 并行任务 25、38、40 仍分别在地形查询、范围擦除和特殊混合旋转图片上暂停。遮罩、灯光与章节文字可能有差异。尚未与原版同帧对照，未完成完整序章、战斗、第三样本或通关验收。

- 3.739 的可变数据库表 17 原有 8 行。按工程字段 30000 推断其行数关联到可变数据库表 0，补齐至 17 行，保留已有数据。关联链检查越界、循环和扩容上限。公共事件 48 的初始化继续执行到公共事件 124 下标 20 的指令 250，参数 [5,1600000,1600026,69632,1600023]。表 5 有 16 行，表 0 有 17 行，仍需核对运行时索引与原版越界语义。前台可移动时仍须检查 parallel_issues。
- Windows MSVC Release，核心 9a19a25 加本地修改，wolf-preview.exe SHA-256 为 D63D4B86832CB2766FF43F79B3474A7ABC049066BD03B3404391CF8B8566979C。34 项 unittest 全部通过。wolf-vm-test、两个样本的 SDL 第 0 项 play、2.10 的 confirm 与 3.739 的调试冒烟均通过。

#### 本轮字段对照

- [WodiLib 事件定义](https://github.com/kameske/WodiLib/tree/f8d74b5565f38cc550b37e26b63e105c4691be2d/WodiLib/WodiLib/Event/EventCommand)（MIT）中的 CharaMoveCommandCode、SetVariable、OverwriteMapChips、TransitionWithOption、DBManagementGetDataLength 和 DBManagementGetItemLength。
- [wolf-rs](https://github.com/mea1224/wolf-rs/tree/0d9894872164077aadc6b04816bb94ba527ef2e1/crates)（MPL-2.0）中的 wolf-ir/src/native_startup.rs、wolf-player/src/native_scene/route.rs、tile_commands.rs、native_media.rs 和 native_audio.rs。用来核对公共事件参数位、动作、相邻图块、窗口和声音字段。存档单独定义。
- WOLF 官方帮助的[文本控制符](https://silversecond.com/WolfRPGEditor/Help/06specialword.html)、[声音](https://silversecond.com/WolfRPGEditor/Help/04ev_sound.html)和[存档](https://silversecond.com/WolfRPGEditor/Help/04ev_file.html)。新版帮助与第三方实现均须继续用同版本原程序实测核对。

### 2026-12-15 标题并行任务、对白窗口、灯光与回放

- 起始地图和图块属性在执行标题公共事件前就需要可读。保留标题场景标记，首次转移后才交给地图宿主。标题等待和剧情使用同一图片队列。支持 176 继续循环、单次计数循环内的辅助标签、字符串变量指定窗口图、位置和透明度独立插值、图片旋转与乘算。标题等待中的淡出、二次移动、循环边界和无声地形有独立断言。
- 2.10 的 25、38、40 号并行任务在已测路线上不再报告失败。脚步声事件先查询地形，移动时按数据库播放短音效。文件名、音量和频率都为空或零的音效不入队，音效频率为零时按默认值处理，仍待逐项听音对照。原 SDL 测试预期漏掉了脚本的 500 号图片。对照事件和设备日志，地图 1、2 无该灯光，地图 3 有，进入 86 消失，回 3 恢复。增加并行错误断言及图层检查。第 2100 帧有 99000 号头像，文字坐标 (10,432)，字号 20。
- 3.739 的 63 号公共事件能绘制 19500 号窗口。124 号公共事件下标 20 的 250 已确认访问表 5 的第 16 号记录、第 0 列，实际只有 0 到 15 号记录，表 5 没有关联标记。保留诊断，待用同版本原程序核对越界语义。样例回放只容许这一项已知错误。
- 对照 [WOLF 系统变量说明](https://silversecond.com/WolfRPGEditor/Help/06systemvalue.html) 的 Sys1、2、8、12、35，沿用上节所列版本的 WodiLib EventCommandCode、PictureDrawType 和 wolf-rs native_media.rs 核对循环、混合与旋转单位。对白显示时保存位置，后续并行写入只影响下一句。Android 使用脚本位置，桌面 SDL 仍有侧栏预览。
- Windows MSVC Release，核心 9a19a25 加本地改动，wolf-preview.exe SHA-256 为 276CA511EB0A498C9704647F2A6EA991010C523B626704745CBE2206AA639EFD。34 项 unittest、wolf-vm-test、官方样例 SDL 调试冒烟与 2.10 标题冒烟通过。Android 固定帧回放与快照属于宿主测试工具，见同级 wolf-runtime-android 的 tests/tas/README.md 和 docs/android-validation.md。

## 2026-12-15 儿童房连续调查

- 核心 9a19a25 加本地修改，Windows Release 预览器 SHA-256 为 08C80F2E3F45BDA4D76E6707669FE261D7B8E93D68E985C1BEE8FBD48B630981。34 项 unittest、VM、官方样例 SDL 调试冒烟和 2.10 标题冒烟通过。
- 参照上文版本的 wolf-rs（MPL-2.0）native_scene/route.rs、route_host.rs 和 native_media/screen.rs 核对相对跳跃、落点和闪烁。WodiLib（MIT）CharaMoveCommandCode 用于核对路线赋值。尾部数值参数暂按零补齐，仍需与原程序对照。
- 2.10 地图 3 事件 5 下标 4 的音效淡入、公共事件 2 的变量表号和事件 7 下标 7 的省略参数已通过回放。地图并行页 16 的光效未验证。桌面继续推进床边剧情后，地图 3 事件 8 第二页下标 3 的空文件名 BGS 指令 140 仍会暂停。

## 2026-12-15 走廊与存档点

- 核心 9a19a25 加本地修改，Windows Release 预览器 SHA-256 为 006FF5733C83E44F3879626CB2CE2057A85DBF2DC7650D9E5D72C0723C292A6F。34 项 unittest、VM、官方样例 SDL 调试冒烟和 2.10 标题冒烟通过。正常解释器遇到同名同编号的商店调用也执行游戏原始事件。样例调试模式的商店快捷逻辑不计入兼容性验收。
- 沿用上文版本的 wolf-rs（MPL-2.0）wolf-ir/src/startup.rs、native_audio.rs、native_scene/trigger.rs 和 route.rs，以及 WodiLib（MIT）的 ScrollScreen、ScrollSpeed、TransferBase、ControlStandardKeySet 与 StandardKeyInputControlType。交叉核对背景音停止、页条件归属、接触范围、动作、半格坐标、镜头和按键字段。镜头暂按标准速度每八帧一格推算，斜向路线按各轴原速移动，未完成同版本逐帧对照。
- 2.10 最初停在地图 3 事件 8 第二页下标 3 的空 BGS。修复后经地图 81、3、4、5、4、3 回到 4。曾在地图 4 事件 1 下标 15 读取错误的局部变量，地图 5 事件 0 下标 5 不支持镜头移动，地图 3 事件 13 下标 24 不支持图片换帧，地图 4 事件 1 下标 141 无法给尚未激活的事件指定临时图像。存档点首次使用后切页应保留半格坐标，以便再次调查。以上均加入回归。
