#version 450
layout(location = 0) in vec3 uvLayer;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 viewPosition;
layout(location = 3) in vec2 light;  // in luxels
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2DArray textures;
layout(set = 2, binding = 1) uniform sampler2D lightMap;
layout(set = 3, binding = 0) uniform Surface { vec4 fogColor; vec4 params; vec4 flashAt; vec4 flashColor; };  // x=fog start, y=fog end, z=alpha, w=brightness
void main() {
  vec3 baked = texture(lightMap, light / vec2(textureSize(lightMap, 0))).rgb;
  vec3 lit = min(texture(textures, uvLayer).rgb * color * baked * params.w * 2.0, vec3(1.0));  // 2x overbright
  if (params.z < 0.0) {  // fire: the brighter it is, the more it hides
    outColor = vec4(lit, min(max(lit.r, max(lit.g, lit.b)) * 1.3, 1.0));
    return;
  }
  // One moving light, for explosions. Its place is in the space of the view, like viewPosition.
  vec3 to = flashAt.xyz - viewPosition;
  float reach = 1.0 - dot(to, to) / (flashAt.w * flashAt.w);
  if (reach > 0.0) {
    vec3 n = normalize(cross(dFdx(viewPosition), dFdy(viewPosition)));
    float facing = abs(dot(n, normalize(to)));
    lit = min(lit + texture(textures, uvLayer).rgb * color * flashColor.rgb * (reach * reach * (0.35 + 0.65 * facing)), vec3(1.0));
  }
  // Distance is measured from the virtual camera, so fog is continuous through portals.
  float fog = clamp((length(viewPosition) - params.x) / (params.y - params.x), 0.0, 1.0);
  outColor = vec4(mix(lit, fogColor.rgb, fog), params.z);
}
