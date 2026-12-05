# @cane-runtime/three

[English](README.md)

在 Three.js r184 的 `WebGLRenderer` 中播放 Cane 编辑器导出的 `.json` 或 `.caneb` 动画文件。角色位于局部 XY 平面，Y 轴向上，可以使用正交或透视相机。

## 安装

在仓库根目录构建两个 npm 包。

```sh
pnpm install --frozen-lockfile
pnpm --dir cane-three build
pnpm --dir cane-ts/cane-core pack
pnpm --dir cane-three pack
```

在游戏工程中安装这两个本地压缩包和 `three@0.184.0`。下列命令中的路径指向刚才生成的文件。

```sh
npm install three@0.184.0 /path/to/cane-runtime-core-0.2.0-dev.1.tgz /path/to/cane-runtime-three-0.2.0-dev.1.tgz
```

## 播放

```ts
import { Timer } from "three";
import { CaneSkeleton, loadAsset } from "@cane-runtime/three";

const asset = await loadAsset("/characters/hero.caneb");
const hero = new CaneSkeleton(asset);
scene.add(hero);
hero.state.set(0, asset.runtime.data.animations.get("walk")!, true);

const timer = new Timer();
renderer.setAnimationLoop(time => {
  timer.update(time);
  hero.update(timer.getDelta());
  renderer.render(scene, camera);
});
```

每个角色独立持有骨骼、轨道、约束状态和绘制缓冲。多个角色可以共享同一个资源。包入口同时导出 TS Core 的换肤、附件、权重变形、序列帧、事件、约束、坐标转换和命中查询接口。

- 在 `beforeWorldUpdate(skeleton)` 中修改骨骼或 IK 目标，在 `afterGeometryUpdate(skeleton)` 中读取约束与裁剪后的结果。`refresh()` 只同步已求值的姿势。`onEvent(event)` 接收关键帧事件和轨道生命周期事件。
- `hero.boneAnchor(boneIndex).add(object)` 让场景物体跟随骨骼，保留剪切、镜像和物体自身的局部变换。`hero.setSlotObject(slotIndex, object, {before, followAttachment, clip})` 将物体插入动态插槽顺序，默认绘制在附件之后，跟随附件显隐和裁剪边界。原生材质会跟随插槽透明度，自定义着色器可以通过 `opacity` uniform 接收它。传 `null` 可取回挂件。多个带挂件的角色重叠时，可以为角色设置不同的 Three `renderOrder` 来指定前后层次。
- 场景中的移动和旋转会驱动物理约束。角色瞬移后调用 `hero.resetHostMotion()` 可以重设运动参考位置。
- `asset.setTexture(index, page)` 可为所有共享实例换贴图。支持 HTML 图片、Canvas、使用 `premultiplyAlpha: "none"` 解码且未翻转的 ImageBitmap，以及 RGBA8、16F、32F 的 Three DataTexture。颜色空间、透明度模式、过滤、mipmap 和寻址参数均来自导出文件。
- 支持双色着色以及正常、叠加、正片叠底和滤色混合。默认使用 sRGB。在线性目标中合成时，使用 `loadAsset(url, {blendSpace: "linear"})`，呈现到屏幕时执行 Three 的输出颜色转换。
- 默认材质不受光。可在加载选项中传入 `createMaterial: () => new MeshStandardMaterial({roughness: 1})` 接入 Three 场景灯光。表面法线朝向局部 +Z。角色的 `castShadow` 和 `receiveShadow` 在刷新时传递给网格。
- 调用 `hero.dispose()` 释放角色。在最后一个角色释放后调用 `asset.dispose()`。自行传入的图片、纹理和挂件由游戏管理。

在仓库根目录运行 `pnpm --dir cane-ts --filter @cane-runtime/three build` 即可构建 ESM 包和类型声明。应用和适配器应使用同一份 Three.js。
