shader_type spatial;
render_mode unshaded, blend_premul_alpha, depth_draw_never, cull_disabled;

uniform sampler2D cane_atlas;
uniform vec4 cane_filter = vec4(-1.0, 0.0, 0.0, 0.0);
uniform vec4 cane_light = vec4(1.0);
uniform vec4 cane_dark = vec4(0.0);
// 0 = ordinary premultiplied color, 1/2 = multiply/screen destination factor, 3 = alpha only.
uniform float cane_output = 0.0;

vec4 sampleLevel(vec2 uv, float lod, float nearest) {
    if (nearest > 0.5) {
        vec2 size = vec2(textureSize(cane_atlas, int(lod)));
        uv = (floor(uv * size) + vec2(0.5)) / size;
    }
    return textureLod(cane_atlas, uv, lod);
}
vec4 atlasColor(vec2 uv) {
    if (cane_filter.x < 0.0) { return texture(cane_atlas, uv); }
    vec2 texels = uv * vec2(textureSize(cane_atlas, 0));
    float footprint = max(length(dFdx(texels)), length(dFdy(texels)));
    if (footprint <= 1.0) { return sampleLevel(uv, 0.0, cane_filter.y); }
    float lod = min(log2(footprint), cane_filter.w);
    if (cane_filter.z < 0.5) { return sampleLevel(uv, floor(lod + 0.5), cane_filter.x); }
    float lower = floor(lod);
    return mix(sampleLevel(uv, lower, cane_filter.x), sampleLevel(uv, min(lower + 1.0, cane_filter.w), cane_filter.x), fract(lod));
}
void fragment() {
    vec4 texel = atlasColor(UV);
    float alpha = texel.a * cane_light.a;
    vec3 rgb = (texel.rgb * cane_light.rgb + (vec3(texel.a) - texel.rgb) * cane_dark.rgb * cane_dark.a) * cane_light.a;
    if (cane_output == 1.0) { rgb += vec3(1.0 - alpha); alpha = 1.0 - alpha; }
    else if (cane_output == 2.0) { rgb = vec3(1.0) - rgb; alpha = 1.0 - alpha; }
    else if (cane_output == 3.0) { rgb = vec3(0.0); }
    ALBEDO = rgb;
    ALPHA = alpha;
}
