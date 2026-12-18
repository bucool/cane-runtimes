import { generateTextureBatchBit, generateTextureBatchBitGl, type HighShaderBit } from "pixi.js";

export const FLAG_LINEAR_BLEND = 16;

// Pixi caches sampler uploads by uniform name, including across shader variants.
function glTextureBit(count: number): HighShaderBit {
  const bit = generateTextureBatchBitGl(count);
  if (count !== 1) return bit;
  return {
    ...bit,
    fragment: {
      header: bit.fragment!.header!.replace("uTextures[1]", "uCaneSingleTexture"),
      main: bit.fragment!.main!.replaceAll("uTextures[0]", "uCaneSingleTexture"),
    },
  };
}

/** WebGL 1 uses native filtering and decodes the packed flags per vertex. */
export function webGL1BatchBit(count: number, light: boolean): HighShaderBit {
  const base = glTextureBit(count);
  return {
    name: "cane-webgl1",
    vertex: {
      header: `${base.vertex!.header}
        in vec4 aLight;
        out vec4 vLight;
        out vec3 vFlags;
        ${light ? "" : "in vec4 aDarkAndFlags; out vec3 vDark;"}`,
      main: `${base.vertex!.main}
        vLight = aLight;
        ${light ? "" : "vDark = aDarkAndFlags.rgb;"}
        float flags = floor(${light ? "aTextureIdAndRound.x * .5" : "aDarkAndFlags.a * 255.0 + .5"});
        vFlags = mod(floor(flags / vec3(2.0, 4.0, 8.0)), 2.0);`,
      end: `if (mod(aTextureIdAndRound.x, 2.0) > .5) gl_Position.xy = roundPixels(gl_Position.xy, uResolution);`,
    },
    fragment: {
      header: `${base.fragment!.header}
        in vec4 vLight;
        in vec3 vFlags;
        ${light ? "" : "in vec3 vDark;"}`,
      main: base.fragment!.main!,
      end: `
        vec3 rgb = outColor.rgb;
        if (vFlags.y > .5) rgb = outColor.a > 0.0 ? rgb / outColor.a : vec3(0.0);
        if (vFlags.x > .5) {
          rgb = mix(rgb * 12.92, 1.055 * pow(rgb, vec3(1.0 / 2.4)) - .055, step(vec3(.0031308), rgb));
        }
        rgb = clamp(${light ? "rgb * vLight.rgb" : "mix(vDark, vLight.rgb, rgb)"}, 0.0, 1.0);
        float alpha = outColor.a * vLight.a;
        if (vFlags.z > .5) {
          finalColor = vec4(rgb * (vColor.a > 0.0 ? vColor.rgb / vColor.a : vec3(0.0)), alpha * vColor.a);
        } else {
          finalColor = vec4(rgb * alpha, alpha) * vColor;
        }`,
    },
  };
}

/**
 * Standard sRGB textures use hardware filtering. Conversion between texture and
 * working color spaces occurs before filtering; both batch families share it.
 * Keep texture selection inside a runtime-bounded tap loop and color conversion
 * outside that selection. Passing each sampler to a four-tap color function
 * makes drivers inline the entire conversion for every texture slot, delaying
 * the first frame by seconds. This preserves texel addressing and interpolation.
 */
export function caneTextureBit(maxTextures: number, light: boolean, gpu: boolean): HighShaderBit {
  const base = gpu ? generateTextureBatchBit(maxTextures) : glTextureBit(maxTextures);
  const flags = light ? "vCaneFlags"
    : (gpu ? "u32(round(vDarkAndFlags.a * 255.0))" : "uint(vDarkAndFlags.a * 255.0 + 0.5)");
  const main = Array.from({ length: maxTextures }, (_, i) => gpu
    ? `${i === 0 ? "if" : "else if"} (vTextureId == ${i}u) { caneRaw = textureLoad(textureSource${i + 1}, canePosition, 0); }`
    : `${i === 0 ? "if" : "else if"} (vTextureId < ${i}.5) { caneRaw = texelFetch(${maxTextures === 1 ? "uCaneSingleTexture" : `uTextures[${i}]`}, canePosition, 0); }`).join("\n");
  const dimensions = Array.from({ length: maxTextures }, (_, i) => gpu
    ? `${i === 0 ? "if" : "else if"} (vTextureId == ${i}u) { caneSize = vec2<f32>(textureDimensions(textureSource${i + 1}, 0)); }`
    : `${i === 0 ? "if" : "else if"} (vTextureId < ${i}.5) { caneSize = vec2(textureSize(${maxTextures === 1 ? "uCaneSingleTexture" : `uTextures[${i}]`}, 0)); }`).join("\n");
  const filter = `caneRaw = caneConvert(caneRaw, ${flags});
          if ((caneTap & 1) == 0) { caneLeft = caneRaw; }
          else {
            caneRaw = mix(caneLeft, caneRaw, caneFraction.x);
            if (caneTap == 1) { outColor = caneRaw; }
            else { outColor = mix(outColor, caneRaw, caneFraction.y); }
          }`;
  return {
    name: `cane-textures-${light ? "light" : "two-color"}`,
    vertex: {
      ...base.vertex,
      header: `${base.vertex?.header ?? ""}\n${gpu
        ? "@out @interpolate(flat) vCaneSampling: u32;"
        : "flat out uint vCaneSampling;"}`,
      main: `${base.vertex?.main ?? ""}\nvCaneSampling = ${gpu ? "aTextureIdAndRound.x" : "uint(aTextureIdAndRound.x + .5)"} >> 6u;`,
    },
    fragment: {
      header: `${base.fragment?.header ?? ""}\n${gpu
        ? "@in @interpolate(flat) vCaneSampling: u32;"
        : "flat in uint vCaneSampling;"}\n${gpu ? SAMPLE_WGSL : SAMPLE_GLSL}`,
      main: gpu ? /* wgsl */`
        var uvDx = dpdx(vUV);
        var uvDy = dpdy(vUV);
        if ((${flags} & 18u) == 0u) {
          ${base.fragment!.main!.replace(/var uvD[xy] = dpd[xy]\(vUV\);/g, "")}
        } else {
        let caneSettings = vCaneSampling;
        var caneSize = vec2<f32>(1.0);
        ${dimensions}
        let caneFootprint = max(length(uvDx * caneSize), length(uvDy * caneSize));
        let caneInterpolate = (caneSettings & select(2u, 1u, caneFootprint > 1.0)) != 0u;
        let canePoint = vUV * caneSize - select(vec2<f32>(0.0), vec2<f32>(0.5), caneInterpolate);
        let canePixel = vec2<i32>(floor(canePoint));
        let caneP0 = canePixelAddress(canePixel, caneSize, caneSettings);
        let caneP1 = canePixelAddress(canePixel + vec2<i32>(1), caneSize, caneSettings);
        var caneLeft = vec4<f32>(0.0);
        let caneFraction = fract(canePoint);
        let caneTapCount = select(1, 4, caneInterpolate);
        for (var caneTap = 0; caneTap < caneTapCount; caneTap++) {
          let canePosition = vec2<i32>(select(caneP0.x, caneP1.x, (caneTap & 1) != 0),
            select(caneP0.y, caneP1.y, caneTap >= 2));
          var caneRaw = vec4<f32>(0.0);
          ${main}
          ${filter}
        }
        if (!caneInterpolate) { outColor = caneLeft; }
        }
      ` : /* glsl */`
        if ((${flags} & 18u) == 0u) {
          ${base.fragment!.main}
        } else {
        uint caneSettings = vCaneSampling;
        vec2 caneSize = vec2(1.0);
        ${dimensions}
        float caneFootprint = max(length(dFdx(vUV * caneSize)), length(dFdy(vUV * caneSize)));
        bool caneInterpolate = caneHas(caneSettings, caneFootprint > 1.0 ? 1u : 2u);
        vec2 canePoint = vUV * caneSize - (caneInterpolate ? .5 : 0.0);
        vec2 canePixel = floor(canePoint);
        ivec2 caneP0 = canePixelAddress(canePixel, caneSize, caneSettings);
        ivec2 caneP1 = canePixelAddress(canePixel + 1.0, caneSize, caneSettings);
        vec4 caneLeft = vec4(0.0);
        vec2 caneFraction = fract(canePoint);
        int caneTapCount = caneInterpolate ? 4 : 1;
        for (int caneTap = 0; caneTap < caneTapCount; caneTap++) {
          ivec2 canePosition = ivec2((caneTap & 1) != 0 ? caneP1.x : caneP0.x,
            caneTap >= 2 ? caneP1.y : caneP0.y);
          vec4 caneRaw = vec4(0.0);
          ${main}
          ${filter}
        }
        if (!caneInterpolate) { outColor = caneLeft; }
        }
      `,
    },
  };
}

const COLOR_GLSL = `
vec3 caneDecode(vec3 c) { return mix(c / 12.92, pow((c + .055) / 1.055, vec3(2.4)), greaterThan(c, vec3(.04045))); }
vec3 caneEncode(vec3 c) { return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - .055, greaterThan(c, vec3(.0031308))); }
bool caneHas(uint flags, uint bit) { return (flags & bit) != 0u; }
`;
const SAMPLE_GLSL = `${COLOR_GLSL}
float caneAddress(float p, float size, float mode) {
  if (mode < .5) return clamp(p, 0.0, size - 1.0);
  float period = mode < 1.5 ? size : size * 2.0;
  float wrapped = mod(p, period);
  return mode > 1.5 && wrapped >= size ? period - 1.0 - wrapped : wrapped;
}
ivec2 canePixelAddress(vec2 p, vec2 size, uint settings) {
  return ivec2(caneAddress(p.x, size.x, float((settings >> 2u) & 3u)),
               caneAddress(p.y, size.y, float(settings >> 4u)));
}
vec4 caneConvert(vec4 c, uint flags) {
  if (caneHas(flags, 2u) != caneHas(flags, 16u)) {
    bool pma = caneHas(flags, 4u);
    if (pma) c.rgb = c.a > .000001 ? c.rgb / c.a : vec3(0.0);
    c.rgb = caneHas(flags, 16u) ? caneDecode(c.rgb) : caneEncode(c.rgb);
    if (pma) c.rgb *= c.a;
  }
  return c;
}

`;

const COLOR_WGSL = `
fn caneDecode(c: vec3<f32>) -> vec3<f32> { return select(c / 12.92, pow((c + .055) / 1.055, vec3<f32>(2.4)), c > vec3<f32>(.04045)); }
fn caneEncode(c: vec3<f32>) -> vec3<f32> { return select(c * 12.92, 1.055 * pow(c, vec3<f32>(1.0 / 2.4)) - .055, c > vec3<f32>(.0031308)); }
`;
const SAMPLE_WGSL = `${COLOR_WGSL}
fn caneAddress(p: i32, size: i32, mode: u32) -> i32 {
  if (mode == 0u) { return clamp(p, 0, size - 1); }
  let period = select(size, size * 2, mode == 2u);
  let wrapped = ((p % period) + period) % period;
  return select(wrapped, period - 1 - wrapped, mode == 2u && wrapped >= size);
}
fn canePixelAddress(p: vec2<i32>, size: vec2<f32>, settings: u32) -> vec2<i32> {
  return vec2<i32>(caneAddress(p.x, i32(size.x), (settings >> 2u) & 3u), caneAddress(p.y, i32(size.y), settings >> 4u));
}
fn caneConvert(value: vec4<f32>, flags: u32) -> vec4<f32> {
  var c = value;
  if (((flags & 2u) != 0u) != ((flags & 16u) != 0u)) {
    let pma = (flags & 4u) != 0u;
    if (pma) { c = vec4<f32>(select(vec3<f32>(0.0), c.rgb / max(c.a, .000001), c.a > .000001), c.a); }
    c = vec4<f32>(select(caneEncode(c.rgb), caneDecode(c.rgb), (flags & 16u) != 0u), c.a);
    if (pma) { c = vec4<f32>(c.rgb * c.a, c.a); }
  }
  return c;
}

`;
