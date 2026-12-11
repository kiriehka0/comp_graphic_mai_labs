#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(set = 0, binding = 0, std140) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 cameraPosition;
    vec4 lightDirection;
    vec4 light;
    vec4 ambient;
    vec4 specular;
} scene;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 texCoord;

void main() {
    // Модель стоит в начале координат. Её локальные координаты совпадают с мировыми.
    worldPosition = position;
    worldNormal = normal;
    texCoord = uv;
    gl_Position = scene.viewProjection * vec4(worldPosition, 1.0);
}
