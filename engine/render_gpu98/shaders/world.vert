#version 450
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inUvLayer;
layout(location = 2) in vec3 inColor;
layout(location = 3) in vec2 inLight;
layout(location = 0) out vec3 uvLayer;
layout(location = 1) out vec3 color;
layout(location = 2) out vec3 viewPosition;
layout(location = 3) out vec2 light;
layout(set = 1, binding = 0) uniform Camera { mat4 viewProj; mat4 view; };
void main() {
  gl_Position = viewProj * vec4(inPosition, 1.0);
  uvLayer = inUvLayer;
  color = inColor;  // surface tint, or Gouraud light on moving things
  light = inLight;
  viewPosition = (view * vec4(inPosition, 1.0)).xyz;
}
