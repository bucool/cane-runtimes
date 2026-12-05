# C++ Core

[English](README.md)

C++17 Core 负责加载 Cane `.json` 或 `.caneb` 动画文件、计算动画与约束、生成最终几何。Godot 和 Unreal 链接同一套实现。

从仓库根目录运行 `cmake -S cane-cpp -B .tmp/cpp/build`，再运行 `cmake --build .tmp/cpp/build --config Release --parallel`。使用目标 `Cane::Core` 接入原生工程。[Core 用法](docs/CORE.md) · [Godot](../cane-godot/README.zh-CN.md) · [Unreal Engine](../cane-unreal/README.zh-CN.md)
