# Data.wolf 只读封包层

`native/archive.cpp` 是独立的只读容器读取层，当前目标是让核心先获得一个安全的虚拟文件入口，再由 Android 宿主决定资源缓存和生命周期。

当前支持：

- DX v3、v4、v5 的旧式 WOLF RPG 封包目录
- WOLF RPG 2.00-2.09 与 2.10 的密钥探测
- 目录表、文件表、文件名表的边界检查和循环检测
- 未压缩文件与 DX LZ 文件读取
- Windows CP932 文件名转 UTF-8；无法转换的名称降级为 `[cp932-十六进制]`

当前不支持：

- WOLF RPG 2.20 之后的 DX6、DX8 和后续自定义加密变体
- 封包写入、覆盖和修改原游戏文件
- `wolf-core` 本身不绑定 Android 字符集实现；Android 宿主通过 `set_archive_name_decoder` 和 `set_text_decoder` 提供 Shift-JIS/GBK 解码

实现对照了公开的 [WOLF RPG 文件格式资料](https://github.com/djytw/wolf-rpg-formats) 与 [wolftools](https://github.com/popupie/wolftools) 的 DX5 目录/压缩规则，但没有把商业游戏资源或第三方仓库代码放入本仓库。
