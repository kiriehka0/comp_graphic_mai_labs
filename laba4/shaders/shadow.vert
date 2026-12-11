#version 450
layout(location = 0) in vec3 position;
layout(set = 0, binding = 0, std140) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
} scene;

void main() {
    // Здесь геометрия проецируется в карту глубины с точки зрения света.
    gl_Position = scene.lightViewProjection * vec4(position, 1.0);
}
