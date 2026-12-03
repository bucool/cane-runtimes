import type { TextureData } from "@cane-runtime/core";

// The installed SDK omits these engine-owned fields from its public declarations.
type TextureStorage = {
  useSRGBLoad: boolean; mipmap: boolean; _gl?: WebGLRenderingContext; resource: WebGLTexture;
  _mipmap: boolean; _mipmapCount: number; maxMipmapLevel: number; gpuMemory: number; internalFormat: number;
};
function storage(texture: Laya.BaseTexture): TextureStorage {
  return (texture as Laya.BaseTexture & { _texture: TextureStorage })._texture;
}
export function hardwareSrgb(texture: Laya.BaseTexture): boolean { return storage(texture).useSRGBLoad; }

/** Laya 3.4.1 retains a WebGL1 POT check even on WebGL2. Prepare owned storage before allocation. */
export function prepareMipmaps(texture: Laya.Texture2D, mipmaps: boolean): void {
  const internal = storage(texture);
  if (mipmaps && internal._gl && !internal.mipmap) {
    internal._mipmap = true;
    internal._mipmapCount = 1 + Math.floor(Math.log2(Math.max(texture.width, texture.height)));
    internal.maxMipmapLevel = internal._mipmapCount - 1;
  }
}

export const colorFunctions = `
vec3 caneToLinear(vec3 c) {
  return mix(c / 12.92, pow(max((c + 0.055) / 1.055, 0.0), vec3(2.4)), step(vec3(0.04045), c));
}
vec3 caneToGamma(vec3 c) {
  return mix(c * 12.92, 1.055 * pow(max(c, 0.0), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}`;

/** Each owned page has its own sampler; borrowed game textures are never modified. */
export function setSampler(texture: Laya.BaseTexture, info: TextureData): void {
  texture.filterMode = info.minFilter === "nearest" ? Laya.FilterMode.Point :
    info.mipmapFilter === "linear" ? Laya.FilterMode.Trilinear : Laya.FilterMode.Bilinear;
  const wraps = { clamp: Laya.WrapMode.Clamp, repeat: Laya.WrapMode.Repeat, mirror: Laya.WrapMode.Mirrored };
  texture.wrapModeU = wraps[info.wrapU]; texture.wrapModeV = wraps[info.wrapV]; texture.anisoLevel = 1;
  // Laya's public FilterMode couples minification and magnification. Set the independent WebGL samplers once.
  const internal = storage(texture), gl = internal._gl;
  if (gl) {
    const previous = gl.getParameter(gl.TEXTURE_BINDING_2D);
    gl.bindTexture(gl.TEXTURE_2D, internal.resource);
    // Laya's generic texture wrapper disables NPOT mips, although the WebGL2 backend supports them.
    if (info.mipmapFilter !== null && !internal.mipmap) gl.generateMipmap(gl.TEXTURE_2D);
    const nearest = info.minFilter === "nearest";
    const min = info.mipmapFilter === null ? nearest ? gl.NEAREST : gl.LINEAR :
      info.mipmapFilter === "nearest" ? nearest ? gl.NEAREST_MIPMAP_NEAREST : gl.LINEAR_MIPMAP_NEAREST :
        nearest ? gl.NEAREST_MIPMAP_LINEAR : gl.LINEAR_MIPMAP_LINEAR;
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, min);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, info.magFilter === "nearest" ? gl.NEAREST : gl.LINEAR);
    const wrapping = { clamp: gl.CLAMP_TO_EDGE, repeat: gl.REPEAT, mirror: gl.MIRRORED_REPEAT };
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrapping[info.wrapU]);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrapping[info.wrapV]);
    gl.bindTexture(gl.TEXTURE_2D, previous);
  }
}

let shader: Laya.Shader3D | undefined;
function conversionShader(): Laya.Shader3D {
  if (shader) return shader;
  shader = Laya.Shader3D.add("CaneTexture");
  const sub = new Laya.SubShader({ a_PositionTexcoord: [0, Laya.ShaderDataType.Vector4] }, {
    u_MainTex: Laya.ShaderDataType.Texture2D, u_MainTex_TexelSize: Laya.ShaderDataType.Vector4,
    u_OffsetScale: Laya.ShaderDataType.Vector4,
  });
  shader.addSubShader(sub);
  const pass = sub.addShaderPass(`
    varying vec2 v_uv;
    void main() { v_uv = a_PositionTexcoord.zw; gl_Position = vec4(a_PositionTexcoord.xy, 0.0, 1.0); }`, `
    precision highp float;
    varying vec2 v_uv;
    ${colorFunctions}
    void main() {
      vec2 size = u_MainTex_TexelSize.zw;
      vec4 p = texture2D(u_MainTex, (floor(v_uv * size) + 0.5) / size);
      #ifdef CANE_HARDWARE_SRGB
        p.rgb = caneToGamma(p.rgb);
      #endif
      #ifdef CANE_PMA
        p.rgb = p.a > 0.0 ? p.rgb / p.a : vec3(0.0);
      #endif
      #ifdef CANE_TO_LINEAR
        p.rgb = caneToLinear(p.rgb);
      #endif
      #ifdef CANE_TO_GAMMA
        p.rgb = caneToGamma(p.rgb);
      #endif
      gl_FragColor = vec4(p.rgb * p.a, p.a);
    }`);
  pass.statefirst = true;
  const state = pass.renderState;
  state.depthTest = Laya.RenderState.DEPTHTEST_OFF; state.depthWrite = false;
  state.cull = Laya.RenderState.CULL_NONE; state.blend = Laya.RenderState.BLEND_DISABLE;
  return shader;
}

/** Convert individual texels to the composition space before bilinear or mip filtering. */
export function normalizeTexture(source: Laya.BaseTexture, info: TextureData, linear: boolean): Laya.BaseTexture {
  const format = Laya.RenderTargetFormat;
  const changedSpace = (info.colorSpace === "linear") !== linear;
  const result = new Laya.RenderTexture(source.width, source.height,
    changedSpace || info.alphaMode === "straight" ? format.R16G16B16A16 : format.R8G8B8A8,
    format.None, info.mipmapFilter !== null, 1, false, false);
  const material = new Laya.Material(); material.setShaderName(conversionShader().name);
  material.setDefine(Laya.Shader3D.getDefineByName("CANE_HARDWARE_SRGB"), hardwareSrgb(source));
  material.setDefine(Laya.Shader3D.getDefineByName("CANE_PMA"), info.alphaMode === "premultiplied");
  material.setDefine(Laya.Shader3D.getDefineByName("CANE_TO_LINEAR"), changedSpace && linear);
  material.setDefine(Laya.Shader3D.getDefineByName("CANE_TO_GAMMA"), changedSpace && !linear);
  const commands = new Laya.CommandBuffer2D();
  try {
    commands.blitTextureQuad(source, result, undefined, shader!, material.shaderData);
    commands.apply();
    // RenderTexture has already allocated one immutable level for NPOT pages. Copy it once into a complete chain.
    if (info.mipmapFilter !== null && storage(result)._gl && !storage(result).mipmap) {
      const view = copyMipmapped(result);
      result.destroy(); setSampler(view, info); return view;
    }
    setSampler(result, info);
    return result;
  } catch (error) { result.destroy(); throw error; }
  finally { commands.clear(); (commands as Laya.CommandBuffer2D & { shaderData: Laya.ShaderData }).shaderData.destroy(); material.destroy(); }
}

function copyMipmapped(source: Laya.RenderTexture): Laya.Texture2D {
  const half = source.colorFormat === Laya.RenderTargetFormat.R16G16B16A16;
  const result = new Laya.Texture2D(source.width, source.height,
    half ? Laya.TextureFormat.R16G16B16A16 : Laya.TextureFormat.R8G8B8A8, true, false, false);
  prepareMipmaps(result, true);
  const input = storage(source), output = storage(result), gl = input._gl! as WebGL2RenderingContext;
  const previousFrame = gl.getParameter(gl.FRAMEBUFFER_BINDING), previousTexture = gl.getParameter(gl.TEXTURE_BINDING_2D);
  const previousRead = gl.getParameter(gl.READ_FRAMEBUFFER_BINDING);
  const framebuffer = gl.createFramebuffer();
  try {
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, input.resource, 0);
    gl.bindTexture(gl.TEXTURE_2D, output.resource);
    gl.copyTexImage2D(gl.TEXTURE_2D, 0, output.internalFormat, 0, 0, source.width, source.height, 0);
    gl.generateMipmap(gl.TEXTURE_2D);
    let pixels = 0;
    for (let w = source.width, h = source.height;; w = Math.max(1, w >> 1), h = Math.max(1, h >> 1)) {
      pixels += w * h; if (w === 1 && h === 1) break;
    }
    output.gpuMemory = pixels * (half ? 8 : 4);
    return result;
  } catch (error) { result.destroy(); throw error; }
  finally {
    gl.bindFramebuffer(gl.FRAMEBUFFER, previousFrame); gl.bindTexture(gl.TEXTURE_2D, previousTexture);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, previousRead);
    gl.deleteFramebuffer(framebuffer);
  }
}
