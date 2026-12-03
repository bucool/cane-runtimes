import { director, EffectAsset, gfx, Material, Rect, renderer, rendering, sys } from "cc";

type Camera = renderer.scene.Camera;
type Scene = renderer.RenderScene;
type Pipeline = rendering.BasicPipeline;
type Pass = rendering.BasicRenderPassBuilder;
declare const __caneColorBatches: {
  ranges(camera: Camera): number[];
  assign(target: Scene, source: Scene, first: number, end: number): void;
};

// Bind forwarded methods to their actual engine object, including native JSB objects.
function override<T extends object>(object: T, methods: Partial<T>): T {
  return new Proxy(object, { get(target, key) {
    const value = Reflect.get(methods, key) ?? Reflect.get(target, key);
    return typeof value === "function" ? value.bind(key in methods ? methods : target) : value;
  } });
}

/** Add ordered Linear UI composition to a registered Cocos pipeline. Returns its disposer. */
export function installColorPipeline(effect: EffectAsset, name = "Builtin"): () => void {
  const base = rendering.getCustomPipeline(name), root = director.root!;
  if (sys.isNative && typeof __caneColorBatches === "undefined")
    throw new Error("Cane Linear composition requires the native batch plugin included in the extension");
  const required = gfx.FormatFeatureBit.RENDER_TARGET | gfx.FormatFeatureBit.SAMPLED_TEXTURE;
  if ((root.device.getFormatFeatures(gfx.Format.RGBA16F) & required) !== required)
    throw new Error("Cane Linear composition requires sampled RGBA16F render targets");
  const pool: { camera: Camera; scene: Scene }[] = [];
  const materials = [0, 1, 2].map(mode => {
    const material = new Material();
    material.initialize({ effectAsset: effect, technique: 2, defines: {
      CANE_DECODE: mode === 1, CANE_ENCODE: mode === 2,
    } });
    return material;
  });
  effect.addRef();
  const sampler = root.device.getSampler(new gfx.SamplerInfo(gfx.Filter.POINT, gfx.Filter.POINT,
    gfx.Filter.NONE, gfx.Address.CLAMP, gfx.Address.CLAMP, gfx.Address.CLAMP));
  let used = 0;
  function ranges(camera: Camera): number[] {
    if (sys.isNative) return __caneColorBatches.ranges(camera);
    const result: number[] = [], batches = camera.scene!.batches;
    for (let i = 0; i < batches.length; i++) {
      const batch = batches[i]!;
      if (!(camera.visibility & batch.visFlags)) continue;
      const linear = batch.passes[0]?.defines.CANE_LINEAR_BLEND ? 1 : 0;
      if (!result.length || result[result.length-1] !== linear) result.push(i, i+1, linear);
      else result[result.length-2] = i+1;
    }
    return result;
  }

  function copy(ppl: Pipeline, source: string | gfx.Texture, target: string, width: number, height: number, mode: number): void {
    const pass = ppl.addRenderPass(width, height, "cane-color");
    pass.addRenderTarget(target, gfx.LoadOp.DISCARD, gfx.StoreOp.STORE);
    if (typeof source === "string") pass.addTexture(source, "caneBackground", sampler);
    else { pass.setTexture("caneBackground", source); pass.setSampler("caneBackground", sampler); }
    const signs = root.device.capabilities;
    // Cocos already orients its full-screen quad's UVs for the backend.
    pass.setFloat("caneFlip", signs.screenSpaceSignY < 0 && signs.clipSpaceSignY < 0 ? -1 : 1);
    pass.addQueue(rendering.QueueHint.NONE).addFullscreenQuad(materials[mode]!, 0);
  }

  function segment(source: Camera): { camera: Camera; scene: Scene } {
    let item = pool[used++];
    if (!item) {
      const scene = root.createScene({ name: "Cane color segment" }), camera = root.createCamera();
      camera.initialize({ name: "Cane color segment", node: source.node, projection: source.projectionType, window: source.window, priority: source.priority });
      source.window.detachCamera(camera);
      camera.attachToScene(scene);
      pool.push(item = { camera, scene });
    }
    const camera = item.camera;
    camera.node = source.node; camera.window = source.window;
    camera.projectionType = source.projectionType;
    // The getter is already rotated/flipped; the setter expects the original oriented rectangle.
    const v = source.viewport, rect = new Rect(v.x, v.y, v.width, v.height);
    switch (source.window.swapchain?.surfaceTransform) {
      case gfx.SurfaceTransform.ROTATE_90: rect.set(v.y, 1-v.x-v.width, v.height, v.width); break;
      case gfx.SurfaceTransform.ROTATE_180: rect.set(1-v.x-v.width, 1-v.y-v.height, v.width, v.height); break;
      case gfx.SurfaceTransform.ROTATE_270: rect.set(1-v.y-v.height, v.x, v.height, v.width); break;
    }
    if (root.device.capabilities.screenSpaceSignY < 0) rect.y = 1-rect.y-rect.height;
    camera.setViewportInOrientedSpace(rect);
    camera.orthoHeight = source.orthoHeight; camera.fov = source.fov; camera.fovAxis = source.fovAxis;
    camera.nearClip = source.nearClip; camera.farClip = source.farClip;
    camera.aperture = source.aperture; camera.shutter = source.shutter; camera.iso = source.iso;
    camera.visibility = source.visibility;
    camera.setFixedSize(source.width, source.height); camera.update(true);
    if (!sys.isNative) item.scene.removeBatches();
    return item;
  }

  function drawUI(ppl: Pipeline, camera: Camera, gamma: string, linear: string, depth: string,
    viewport: gfx.Viewport, clearDepth: boolean, groups: number[]): void {
    const width = camera.window.width, height = camera.window.height;
    let isLinear = false;
    for (let i = 0; i < groups.length; i += 3) {
      const nextLinear = !!groups[i+2];
      if (nextLinear !== isLinear) copy(ppl, isLinear ? linear : gamma, nextLinear ? linear : gamma,
        width, height, nextLinear ? 1 : 2);
      isLinear = nextLinear;
      const active = segment(camera);
      const pass = ppl.addRenderPass(width, height, "default");
      pass.addRenderTarget(isLinear ? linear : gamma, gfx.LoadOp.LOAD, gfx.StoreOp.STORE);
      pass.addDepthStencil(depth, clearDepth ? gfx.LoadOp.CLEAR : gfx.LoadOp.LOAD, gfx.StoreOp.STORE);
      clearDepth = false;
      pass.setViewport(viewport);
      pass.addQueue(rendering.QueueHint.BLEND).addScene(active.camera, rendering.SceneFlags.UI);
      if (sys.isNative) __caneColorBatches.assign(active.scene, camera.scene!, groups[i]!, groups[i+1]!);
      else for (let b = groups[i]!; b < groups[i+1]!; b++) active.scene.addBatch(camera.scene!.batches[b]!);
    }
    if (isLinear) copy(ppl, linear, gamma, width, height, 2);
  }

  const builder: rendering.PipelineBuilder = {
    windowResize: (...args) => base.windowResize?.(...args),
    onGlobalPipelineStateChanged: () => base.onGlobalPipelineStateChanged?.(),
    setup(cameras, ppl) {
      const groups = new Map<Camera, number[]>();
      for (const camera of cameras) if (camera.scene) groups.set(camera, ranges(camera));
      const windows = new Set(cameras.filter(camera => groups.get(camera)?.some((value,i) => i%3 === 2 && value))
        .map(camera => camera.window));
      if (!windows.size) { base.setup(cameras, ppl); return; }
      used = 0;
      const initialized = new Set<renderer.RenderWindow>();
      for (const window of windows) {
        const format = window.framebuffer.colorTextures[0]!.format;
        ppl.addRenderTarget(`${window.colorName}-cane-gamma`, format, window.width, window.height);
        ppl.addRenderTarget(`${window.colorName}-cane-linear`, gfx.Format.RGBA16F, window.width, window.height);
        ppl.addDepthStencil(`${window.depthStencilName}-cane`, gfx.Format.DEPTH_STENCIL, window.width, window.height);
      }
      for (const camera of cameras) {
        const window = camera.window;
        if (!windows.has(window)) { base.setup([camera], ppl); continue; }
        const gamma = `${window.colorName}-cane-gamma`, linear = `${window.colorName}-cane-linear`;
        const depth = `${window.depthStencilName}-cane`;
        if (!initialized.has(window)) {
          // A persistent RenderTexture may contain a backdrop produced before this camera/frame.
          const viewport = camera.viewport;
          if (!window.swapchain && (!(camera.clearFlag & gfx.ClearFlagBit.COLOR) ||
              viewport.x !== 0 || viewport.y !== 0 || viewport.width !== 1 || viewport.height !== 1))
            copy(ppl, window.framebuffer.colorTextures[0]!, gamma, window.width, window.height, 0);
          initialized.add(window);
        }
        const targetName = (value: string) => value === window.colorName ? gamma :
          value === window.depthStencilName ? depth : value;
        let ui: { viewport: gfx.Viewport; depth: string } | undefined;
        const intercepted = override(ppl, {
          addRenderPass(...args): Pass {
            const pass = ppl.addRenderPass(...args);
            let depthName = "";
            let viewport = new gfx.Viewport(0, 0, window.width, window.height);
            return override(pass, {
              addRenderTarget: (value, ...rest) => pass.addRenderTarget(targetName(value), ...rest),
              addTexture: (value, ...rest) => pass.addTexture(targetName(value), ...rest),
              addDepthStencil(value, load, _store, ...rest) {
                depthName = targetName(value);
                pass.addDepthStencil(depthName, load, gfx.StoreOp.STORE, ...rest);
              },
              setViewport(value) { viewport = new gfx.Viewport().copy(value); pass.setViewport(value); },
              addQueue(...queueArgs) {
                const queue = pass.addQueue(...queueArgs);
                return override(queue, {
                  addScene(sceneCamera, flags, ...rest) {
                    if (sceneCamera === camera && (flags & rendering.SceneFlags.UI)) {
                      ui = { viewport, depth: depthName };
                      flags &= ~rendering.SceneFlags.UI;
                    }
                    return queue.addScene(sceneCamera, flags, ...rest);
                  },
                });
              },
            });
          },
        });
        base.setup([camera], intercepted);
        if (ui) drawUI(ppl, camera, gamma, linear, ui.depth || depth, ui.viewport, !ui.depth, groups.get(camera)!);
      }
      for (const window of windows)
        copy(ppl, `${window.colorName}-cane-gamma`, window.colorName, window.width, window.height, 0);
    },
  };
  rendering.setCustomPipeline(name, builder);
  let disposed = false;
  return () => {
    if (disposed) return;
    disposed = true;
    if (rendering.getCustomPipeline(name) === builder) rendering.setCustomPipeline(name, base);
    for (const item of pool) { item.camera.destroy(); root.destroyScene(item.scene); }
    for (const material of materials) material.destroy();
    effect.decRef();
    pool.length = 0;
  };
}
