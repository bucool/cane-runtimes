import { BlendMode, skinningShader } from "@cane-runtime/core";
import { colorFunctions } from "./texture.js";

const vertex = (influences: number) => `
${influences ? skinningShader(influences) : ""}
#define a_position (${influences ? "caneSkinVertex()" : "a_canePosition"} * vec2(1.0, -1.0))
#include "Sprite2DVertex.glsl";
varying vec4 v_dark;
void main() {
  vertexInfo info;
  getVertexInfo(info);
  v_texcoord = a_uv;
  v_color = a_color;
  v_dark = a_dark;
  #ifdef LIGHT2D_ENABLE
    lightAndShadow(info);
  #endif
  gl_Position = getPosition(a_position.xy);
}`;

const fragment = `
precision highp float;
#include "Sprite2DFrag.glsl";
uniform sampler2D u_caneTexture;
varying vec4 v_dark;
${colorFunctions}
void main() {
  clip();
  vec4 pixel = texture2D(u_caneTexture, v_texcoord);
  pixel.rgb = pixel.a > 0.0 ? pixel.rgb / pixel.a : vec3(0.0);
  vec3 light = v_color.rgb;
  vec3 dark = v_dark.rgb;
  #ifdef CANE_LINEAR_COLOR
    light = caneToLinear(light);
    dark = caneToLinear(dark);
  #endif
  pixel.rgb = pixel.rgb * light + (1.0 - pixel.rgb) * dark * v_dark.a;
  pixel.a *= v_color.a * u_baseRenderColor.a;
  pixel.rgb *= pixel.a;
  #ifdef LIGHT2D_ENABLE
    lightAndShadow(pixel);
  #endif
  gl_FragColor = pixel;
}`;

const declarations = new Map<number, Laya.VertexDeclaration[]>();
function shaderName(bones: number, influences: number): string { return influences ? `Cane2D_${bones}_${influences}` : "Cane2D"; }
export function vertexDeclaration(influences = 0, bones = 0): Laya.VertexDeclaration[] {
  const name = shaderName(bones, influences);
  if (!Laya.Shader3D.find(name)) {
    const shader = Laya.Shader3D.add(name);
    shader.shaderType = Laya.ShaderFeatureType.D2_BaseRenderNode2D;
    const type = Laya.ShaderDataType, base = influences || 1;
    const attributes: {[name: string]: [number, Laya.ShaderDataType]} = {
      a_uv: [base, type.Vector2], a_color: [base + 1, type.Vector4], a_dark: [base + 2, type.Vector4],
    };
    const uniforms: {[name: string]: Laya.ShaderDataType} = {u_caneTexture:type.Texture2D};
    if (influences) {
      for (let i = 0; i < influences; i++) attributes[`a_bind${i}`] = [i,type.Vector4];
      attributes.a_placement = [base + 3,type.Vector2]; uniforms[`u_caneBones[${bones * 2}]`] = type.Vector4;
    } else attributes.a_canePosition = [0,type.Vector2];
    const sub = new Laya.SubShader(attributes, uniforms);
    shader.addSubShader(sub);
    sub.addShaderPass(vertex(influences), fragment);
  }
  let declaration = declarations.get(influences);
  if (!declaration) {
    const format = Laya.VertexElementFormat, base = influences || 1;
    const positions = influences ? Array.from({length:influences}, (_, i) => new Laya.VertexElement(i * 16,format.Vector4,i)) :
      [new Laya.VertexElement(0,format.Vector2,0)];
    const attributes = [new Laya.VertexElement(0,format.Vector2,base),new Laya.VertexElement(8,format.Vector4,base + 1),
      new Laya.VertexElement(24,format.Vector4,base + 2)];
    if (influences) attributes.push(new Laya.VertexElement(40,format.Vector2,base + 3));
    declaration = [new Laya.VertexDeclaration(influences ? influences * 16 : 8,positions),
      new Laya.VertexDeclaration(influences ? 48 : 40,attributes)];
    declarations.set(influences,declaration);
  }
  return declaration;
}

export function createMaterial(texture: Laya.BaseTexture, blend: BlendMode, linear: boolean,
  template?: Laya.Material, bones = 0, influences = 0): Laya.Material {
  vertexDeclaration(influences,bones);
  const material = template ? template.clone() : new Laya.Material();
  if (!template) material.setShaderName(shaderName(bones,influences));
  material.setTexture("u_caneTexture", texture);
  material.setDefine(Laya.Shader3D.getDefineByName("CANE_LINEAR_COLOR"), linear);
  const state = Laya.RenderState;
  material.depthWrite = false;
  material.depthTest = state.DEPTHTEST_OFF;
  material.cull = state.CULL_NONE;
  material.blend = state.BLEND_ENABLE_SEPERATE;
  material.blendEquationRGB = material.blendEquationAlpha = state.BLENDEQUATION_ADD;
  material.blendSrcRGB = blend === BlendMode.Multiply ? state.BLENDPARAM_DST_COLOR : state.BLENDPARAM_ONE;
  material.blendDstRGB = blend === BlendMode.Additive ? state.BLENDPARAM_ONE :
    blend === BlendMode.Screen ? state.BLENDPARAM_ONE_MINUS_SRC_COLOR : state.BLENDPARAM_ONE_MINUS_SRC_ALPHA;
  material.blendSrcAlpha = state.BLENDPARAM_ONE;
  material.blendDstAlpha = blend === BlendMode.Additive ? state.BLENDPARAM_ONE : state.BLENDPARAM_ONE_MINUS_SRC_ALPHA;
  return material;
}
