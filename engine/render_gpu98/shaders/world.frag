#version 450
layout(location = 0) in vec3 uvLayer;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 viewPosition;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2DArray textures;
layout(set = 3, binding = 0) uniform Surface { vec4 fogColor; vec4 params; };  // x=fog start, y=fog end, z=alpha, w=brightness
void main() {
  vec3 lit = min(texture(textures, uvLayer).rgb * color * params.w * 2.0, vec3(1.0));  // 2x overbright
  // Distance is measured from the virtual camera, so fog is continuous through portals.
  float fog = clamp((length(viewPosition) - params.x) / (params.y - params.x), 0.0, 1.0);
  outColor = vec4(mix(lit, fogColor.rgb, fog), params.z);
}
