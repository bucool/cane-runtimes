# Unreal Engine 5.8

[English](README.md)

将 `cane-unreal` 复制到工程的 `Plugins/Cane` 并启用 `Cane` 插件。在游戏模块依赖中添加 `CaneRuntime`。设置 `CANE_CORE_ROOT` 指向仓库的 `cane-cpp/cane-core`。

使用与 Unreal 目标一致的工具链和 C 运行库编译 Core。在 Windows x64 上，把生成的 `cane_core.lib` 放进插件的 `Binaries/ThirdParty/Win64/`，或用 `CANE_CORE_LIBRARY` 指定其绝对路径。导入动画文件和图集后，可以用 `UCaneComponent` 在场景中播放，或用 `UCaneWidget` 在 UMG 中播放。[编译命令和游戏控制](README.md)
