# Godot GDExtension

[English](README.md)

用 Godot 4.5 对应的 `godot-cpp` 源码编译扩展。以 Windows x64 为例，在仓库根目录执行以下命令，将 SDK 路径换成本机路径。

```sh
cmake -S cane-cpp -B .tmp/godot -DCANE_BUILD_GODOT=ON -DCANE_GODOT_CPP_SOURCE=E:/sdk/godot-cpp -DGODOTCPP_TARGET=template_release
cmake --build .tmp/godot --config Release --target cane_godot --parallel
```

将 `cane.gdextension` 放入项目的 `addons/cane/`，将编译出的 `cane_godot.dll` 放入其 `bin/` 子目录。用 `CaneSprite` 在场景中显示角色，或用 `CaneControl` 在 UI 中显示角色。两者都可通过 `get_player()` 控制动画。[资源加载与播放](README.md#assets-and-playback)
