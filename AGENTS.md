# wolf-core 开发约定

## 目标与入口

面向独立桌面播放器、Android 和其他宿主实现通用 C++20 WOLF RPG 兼容核心。以同版本官方 Game.exe 的可观察行为为基准。开始工作时读 [长期目标与验收矩阵](docs/compatibility-goal.md) 和 [当前支持范围](README.md)，检查 git status --short 与相关 diff，保留已有工作。两个仓库独立管理，跨仓改动分别检查和验证。

## 代码归属

- native/archive.cpp、encoding.cpp、map.cpp 负责封包、编码、地图和数据库。读取不可信数据时检查大小、计数、偏移、溢出与路径边界。不同格式按版本或结构分派。
- native/world.cpp、script.cpp、title.cpp、effects.cpp、map_scene.cpp 负责状态、事件、画面与时序。标题、地图、公共事件应共享解释器和逻辑时钟。音频、绘制和输入语义放在核心，禁止核心依赖 JNI、Android、TYN 或桌面窗口。
- native/preview.cpp、scene.cpp、audio.cpp 是 SDL 桌面宿主。native/probe.cpp 是只读诊断入口。tests/ 保存合成夹具和回归。Python 解析器可用于交叉验证，不作为游戏运行依赖。
- 兄弟仓库 Tyranor-Next-WOLF 负责 Android 宿主与 TYN 协议。通过 Git 子模块锁定本仓库的提交并由 CMake 引用，避免复制实现。修改接口后核对桌面和 JNI 调用方。

## 通用性与还原

- 禁止按游戏名、素材名、特定地图、变量组合、坐标或文本特判。游戏自己的事件和数据库决定标题、菜单、剧情、战斗和解锁条件。不得用模拟菜单、调试加钱、跳过指令、替代画面或修改游戏来通过验收。
- 已有静态分支预览、样例任务调试和商店快捷逻辑属于待消除的兼容缺口。保留可复现测试，在通用实现覆盖后移除。调试模式的结果单独标注。
- 按最早差异定位问题，先构造失败用例，再修复通用规则。未实现的行为保留诊断，注明版本、地图、事件、页、指令位置、操作码和参数。未知操作不得静默当作成功。
- 参考实现记录版本、文件和许可证，独立核对字段及行为。仅使用授权样本，原始游戏和存档只读。缓存、截图、日志和测试存档隔离保存在仓库外或忽略目录，禁止提交游戏资源、个人路径和私有数据。

## Windows 验证

在仓库根目录执行。WOLF_SAMPLE 指向包含 Data 的官方 3.739 样例根目录，WOLF_ARCHIVE 指向本地授权的《狂父》v2.01 的 2.10 Data.wolf 文件，测试中的已知计数只适用于这份样本。环境变量仅在当前会话设置。

~~~powershell
git status --short
.\build.ps1
$env:WOLF_PROBE = (Resolve-Path .\build\Release\wolf-probe.exe).Path
uv run --frozen python -m unittest discover -s tests -v
.\build\Release\wolf-vm-test.exe $env:WOLF_SAMPLE
.\build\Release\wolf-preview.exe $env:WOLF_SAMPLE --smoke-test
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE --archive
.\build\Release\wolf-probe.exe $env:WOLF_ARCHIVE --startup
.\build\Release\wolf-preview.exe $env:WOLF_ARCHIVE --startup-test
git diff --check
~~~

按改动范围执行。缺样本时继续可运行的测试，分开记录通过、失败、跳过与未测。桌面冒烟测试含调试路线，不能证明正常通关。真实验收记录版本、输入序列、基准帧和首次差异。行为或支持范围变化同步更新 README 和相关文档。提交描述用中文，保留 feat、fix、test、docs 等小写类型前缀。未经用户授权不推送或发布。
