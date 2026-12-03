import { director, EffectAsset, gfx, Material, renderer } from "cc";
import type { WebGPUDevice } from "cc";
import type { TextureData } from "@cane-runtime/core";

export function hardwareSrgb(texture: gfx.Texture): boolean {
  return gfx.FormatInfos[texture.format]!.name.includes("SRGB");
}

/** Normalize individual texels before filtering; generated mips use the converted colors. */
export function normalizeTexture(source: gfx.Texture, metadata: TextureData, effect: EffectAsset, linear = false): gfx.Texture {
  const device = director.root!.device, format = gfx.Format.RGBA16F;
  const required = gfx.FormatFeatureBit.RENDER_TARGET | gfx.FormatFeatureBit.SAMPLED_TEXTURE | gfx.FormatFeatureBit.LINEAR_FILTER;
  let supported = device.getFormatFeatures(format);
  // Creator 3.8.8 still checks an extension for half-float filtering, which is core in GLES3/WebGL2.
  if (device.gfxAPI === gfx.API.GLES3 || device.gfxAPI === gfx.API.WEBGL2) supported |= gfx.FormatFeatureBit.LINEAR_FILTER;
  if ((supported & required) !== required)
    throw new Error("Cane texture color conversion requires filterable RGBA16F render targets");
  const levels = metadata.mipmapFilter === null ? 1 : Math.floor(Math.log2(Math.max(source.width, source.height))) + 1;
  const usage = gfx.TextureUsageBit.SAMPLED | gfx.TextureUsageBit.COLOR_ATTACHMENT |
    gfx.TextureUsageBit.TRANSFER_SRC | gfx.TextureUsageBit.TRANSFER_DST;
  const output = device.createTexture(new gfx.TextureInfo(gfx.TextureType.TEX2D, usage, format,
    source.width, source.height, gfx.TextureFlagBit.NONE, 1, levels));
  const resources: { destroy(): unknown }[] = [];
  const own = <T extends { destroy(): unknown }>(value: T): T => { resources.push(value); return value; };
  try {
    const buffer = own(device.createBuffer(new gfx.BufferInfo(gfx.BufferUsageBit.VERTEX,
      gfx.MemoryUsageBit.DEVICE, 48, 16)));
    const bottom = device.capabilities.screenSpaceSignY > 0 ? 0 : 1;
    buffer.update(new Float32Array([-1,-1,0,bottom, 3,-1,2,bottom, -1,3,0,2-3*bottom]).buffer);
    const vertices = own(device.createInputAssembler(new gfx.InputAssemblerInfo([
      new gfx.Attribute("a_position", gfx.Format.RGBA32F),
    ], [buffer])));
    vertices.vertexCount = 3;
    const read = gfx.AccessFlagBit.FRAGMENT_SHADER_READ_TEXTURE;
    const passInfo = new gfx.ColorAttachment(format, gfx.SampleCount.X1, gfx.LoadOp.DISCARD, gfx.StoreOp.STORE,
      device.getGeneralBarrier(new gfx.GeneralBarrierInfo(read, read)));
    const renderPass = own(device.createRenderPass(new gfx.RenderPassInfo([passInfo])));
    const command = own(device.createCommandBuffer(new gfx.CommandBufferInfo(device.queue)));
    const emptyLayout = own(device.createDescriptorSetLayout(new gfx.DescriptorSetLayoutInfo()));
    const emptySet = own(device.createDescriptorSet(new gfx.DescriptorSetInfo(emptyLayout)));
    emptySet.update();
    command.begin();
    const draw = (input: gfx.Texture, target: gfx.Texture, width: number, height: number, convert: boolean, filter: gfx.Filter): void => {
      const material = own(new Material());
      material.initialize({ effectAsset: effect, technique: 1, defines: {
        CANE_LINEAR_TEXTURE: convert && metadata.colorSpace === "linear",
        CANE_TO_LINEAR: convert && linear,
        CANE_HARDWARE_SRGB: convert && hardwareSrgb(input),
        CANE_PMA: convert && metadata.alphaMode === "premultiplied",
      } });
      material.setProperty("sourceTexture", input);
      const pass = material.passes[0]!;
      pass.bindSampler(renderer.Pass.getBindingFromHandle(pass.getHandle("sourceTexture")), device.getSampler(
        new gfx.SamplerInfo(filter, filter, gfx.Filter.NONE, gfx.Address.CLAMP, gfx.Address.CLAMP, gfx.Address.CLAMP)));
      pass.update();
      const framebuffer = own(device.createFramebuffer(new gfx.FramebufferInfo(renderPass, [target])));
      const layout = own(device.createPipelineLayout(new gfx.PipelineLayoutInfo([emptyLayout, pass.descriptorSet.layout, emptyLayout])));
      // JSB's PipelineStateInfo constructor ignores arguments; assign the shared fields explicitly.
      const info = Object.assign(new gfx.PipelineStateInfo(), {
        shader: pass.getShaderVariant()!, pipelineLayout: layout, renderPass,
        inputState: new gfx.InputState(vertices.attributes), rasterizerState: pass.rasterizerState,
        depthStencilState: pass.depthStencilState, blendState: pass.blendState,
        primitive: pass.primitive, dynamicStates: pass.dynamicStates,
      });
      const pipeline = own(device.createPipelineState(info));
      command.beginRenderPass(renderPass, framebuffer, new gfx.Rect(0, 0, width, height), [new gfx.Color()], 1, 0);
      command.bindPipelineState(pipeline);
      command.bindInputAssembler(vertices);
      // All sets belong to this pass; WebGPU retains bindings across command buffers.
      command.bindDescriptorSet(0, emptySet);
      command.bindDescriptorSet(1, pass.descriptorSet);
      command.bindDescriptorSet(2, emptySet);
      command.draw(vertices);
      command.endRenderPass();
    };
    if (levels === 1) draw(source, output, source.width, source.height, true, gfx.Filter.POINT);
    else {
      let previous = source;
      for (let level = 0; level < levels; level++) {
        const width = Math.max(1, source.width >> level), height = Math.max(1, source.height >> level);
        const temporary = own(device.createTexture(new gfx.TextureInfo(gfx.TextureType.TEX2D, usage, format, width, height)));
        draw(previous, temporary, width, height, level === 0, level === 0 ? gfx.Filter.POINT : gfx.Filter.LINEAR);
        if (device.gfxAPI === gfx.API.WEBGPU) {
          // Creator 3.8.8 drops mip ranges in its WebGPU framebuffer and blit adapters.
          const gpu = (device as WebGPUDevice).nativeDevice!, encoder = gpu.createCommandEncoder();
          encoder.copyTextureToTexture({ texture: temporary.getTextureHandle() as GPUTexture },
            { texture: output.getTextureHandle() as GPUTexture, mipLevel: level }, { width, height, depthOrArrayLayers: 1 });
          gpu.queue.submit([encoder.finish()]);
        } else {
          const target = own(device.createTexture(new gfx.TextureViewInfo(output, gfx.TextureType.TEX2D, format, level, 1)));
          draw(temporary, target, width, height, false, gfx.Filter.POINT);
        }
        previous = temporary;
      }
    }
    command.end(); device.flushCommands([command]); device.queue.submit([command]);
    return output;
  } catch (error) {
    output.destroy(); throw error;
  } finally {
    for (let i = resources.length - 1; i >= 0; i--) resources[i]!.destroy();
  }
}

export function toLinear(value: number): number {
  return value <= .04045 ? value / 12.92 : ((value + .055) / 1.055) ** 2.4;
}
