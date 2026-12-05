# 在 TapTap Maker 中播放 Cane 动画

将 [Lua Core](../cane-lua/cane-core/) 的 `cane.lua` 和 `cane/` 放进游戏的 `scripts/`，再把本包的 `scripts/` 和 `assets/` 合并到项目同名目录。将编辑器导出的 `.json` 或 `.caneb` 动画文件 连同原图集放入 `assets/`，保留导出时的相对路径。

```lua
local Maker = require("cane_urhox")
local actor
Maker.loadAsync("Actors/hero.caneb", function(asset, err)
    if not asset then print(err); return end
    actor = Maker.new(scene, asset)
    actor:play("walk", true)
end)
```

游戏每帧调用 `actor:update(deltaSeconds)`。若使用独立二维画面，通过 `renderer:SetViewport(0, Maker.viewport(scene, camera))` 设置正交视口，按角色大小调整相机。在启用场景曝光和色调映射的三维视口中，加载时可以传入 `{blendSpace="linear"}`。游戏使用按需下载时，`loadAsync` 会等待动画数据和所有图集就绪。本地已经预下载的文件也可以直接用 `Maker.load`。

`actor.skeleton` 和 `actor.state` 提供多轨混合、事件、皮肤、约束、网格和命中查询。`actor:boneAnchor("hand")` 可挂游戏节点。通过 `actor:update(dt, editPose)` 在采样之后、约束求解之前持续控制骨骼。多个角色可共享同一份资源。结束时先调用 `actor:dispose()`，最后一个角色销毁后再释放共享的 `asset`。

选择性打包的游戏需在资源组中包含动画、图集、`Shaders/Cane/` 和 `RenderPaths/Cane2D.xml`。[完整接入说明](README.md)
