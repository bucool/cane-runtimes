# @cane-runtime/pixi-v8

[English](README.md) | **简体中文**

用于加载和渲染 Cane 骨骼动画的 PixiJS **8.18.1** 适配器。

```ts
import { Application } from "pixi.js";
import { Cane, loadAsset } from "@cane-runtime/pixi-v8";

const app = new Application();
await app.init({ preference: "webgl" });
const { asset, textures } = await loadAsset("/hero.caneb");
const hero = new Cane(asset, textures);
app.stage.addChild(hero);
hero.state.set(0, asset.data.animations.get("walk")!, true);
hero.useTicker(app.ticker);
```

请在初始化 Application 前导入适配器，以注册渲染管线。加载器读取新 JSON 或二进制导出，
通过 Pixi Assets 加载外部图片。贴图可以共享；销毁角色不会销毁贴图，无引用后由宿主卸载。
JSON 导出将贴图描述放在开头，支持流式响应时，贴图请求与剩余动画数据下载重叠。
其他 JSON 字段顺序或不支持流式响应的宿主仍可完整读取后加载。
贴图请求在曲线准备前启动，浏览器原生异步图片解码可与准备过程重叠。
Cane 的专用 Pixi 贴图解析器设置 `preferWorkers: false`，省去图集加载时的 Worker 启动，
保留 Pixi 的图片回退路径和资源生命周期。SVG、压缩纹理等格式沿用 Pixi 原有的解析器选择，
其他 Pixi 资源的加载配置不受影响。
返回的 Promise 在所有贴图和动画准备完成后才兑现。
存储色彩空间、Alpha 方式、过滤、mipmap 和重复方式来自导出记录，在上传前设置。
Pixi Assets 按 URL 缓存，同一 URL 应使用同一组设置。底层 `CaneView` 的第三个构造参数
可传入纹理色彩空间记录。

每个 `Cane` 拥有独立的 `skeleton` 和 `state`。`update(秒数)` 推进动画、约束和几何，
`beforeWorldUpdate` 可在动画采样后、约束求解前修改骨骼。自动更新通过 `useTicker` 显式开启，
传入 null 可停止。`refresh()` 只提交已经计算的几何，不推进动画或物理。
`afterGeometryUpdate` 在投影前调用，供宿主修改最终绘制缓冲区。
设置 `hero.onEvent` 可在每帧求值后接收动画键和轨道生命周期事件。`Cane.update`
每次都会消费事件队列，没有回调时也不会积累事件。直接使用 Core 的宿主自行消费 `state.events`。

普通角色使用一个容器和一个批量绘制节点。适配器按插槽复用记录，直接读取最终顶点、UV、
颜色和绘制顺序；只在上传 GPU 时把 Y 向上坐标转换为 Pixi 坐标。
静态索引共享，裁剪索引检查拓扑变化，缓冲区预留容量不会被当成有效顶点。

`setSlotObject(插槽索引, Pixi对象, 跟随附件显示=true, before=false)` 在对应插槽之后插入对象，跟随骨骼，
并保留对象自身变换。仅在插入对象处拆分绘制列表。传入 null 移除并返回对象。
`before=true` 将对象放到附件之前，并使用该位置的裁剪边界。
插槽对象遵循已经求值的裁剪边界，包括凹多边形、变形、反射骨骼、反向凸包及结束插槽变化。
普通遮罩直接使用模板缓冲；嵌套反向遮罩通过 Pixi 的 Alpha 遮罩隔离，保留父级遮罩。
默认销毁角色会分离插槽对象，`destroy({children:true})` 同时销毁它们。
直接管理内核的宿主可使用较底层的 `CaneView` 提交 `Draw` 数组。

Pixi 默认优先创建 WebGL 2 上下文，失败时自动回退到 WebGL 1。要指定 WebGL 1，可使用
`await app.init({ preference: "webgl", preferWebGLVersion: 1 })`。
WebGL 1、WebGL 2 和 WebGPU 都支持单色和双色着色、普通/相加/正片叠底/滤色混合、直通与预乘 Alpha 贴图。
WebGL 1 使用默认的 gamma 混合，线性贴图在硬件过滤后转为 sRGB。重复寻址和 mipmap
需要宽高均为 2 的幂，使用 32 位索引的大批次需要 `OES_element_index_uint`。

WebGL 2 和 WebGPU 可用 `blendColorSpace="linear"` 开启线性混合。Canvas2D 支持几何、裁剪、Alpha
和混合模式，但不支持完整颜色与线性混合，可读取 `CANE_PIXI_CANVAS_CAPABILITIES`。
线性通道支持 WebGL2、WebGPU 的模板遮罩及深度/模板缓冲；目标须为 mip/layer 0 的
单个 sRGB 编码 rgba8unorm/bgra8unorm 颜色附件。WebGL2 还需要 `EXT_color_buffer_float`，
不支持活动中的底层 scissor 或部分颜色写入遮罩。

在此包运行 `pnpm run build`，输出保存在 `dist/`。浏览器包包含 Core 和适配器，
暴露 `CanePixi`；PixiJS 为外部依赖，须先加载为 `globalThis.PIXI`。

数据和数学约定见[运行时规范](../specification/runtime/RUNTIME.md)。
内核与原生编译器测试覆盖导出几何和查询。WebGL 1、WebGL 2 和 WebGPU 验证覆盖像素与插槽遮罩，
后两者还验证线性混合。Canvas 遵循上述能力边界。性能随设备与工作负载变化，
请按[性能指南](../docs/PERFORMANCE.md)分别测量整帧与加载耗时。
