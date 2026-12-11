#version 450
layout(set = 0, binding = 0, std140) uniform Scene {
    mat4 viewProjection;
    vec4 cameraPosition;
    vec4 lightDirection;
    vec4 light;
    vec4 ambient;
    vec4 specular;
} scene;

layout(set = 0, binding = 1) uniform sampler2D albedoTexture;
layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 texCoord;
layout(location = 0) out vec4 pixel;

vec3 unitOrZero(vec3 v) {
    return v * inversesqrt(max(dot(v, v), 1e-12));
}

void main() {
    // Интерполяция между вершинами меняет длину нормали.
    vec3 N = normalize(worldNormal);
    vec3 L = scene.lightDirection.xyz;
    vec3 V = unitOrZero(scene.cameraPosition.xyz - worldPosition);
    vec3 H = unitOrZero(L + V);

    float diffuse = max(dot(N, L), 0.0);
    // Блик появляется только на стороне, освещённой прямым светом.
    float highlight = diffuse > 0.0
        ? pow(max(dot(N, H), 0.0), scene.specular.w)
        : 0.0;
    vec3 albedo = texture(albedoTexture, texCoord).rgb;
    vec3 ambient = albedo * scene.ambient.rgb * scene.ambient.w;
    vec3 direct = scene.light.rgb * scene.light.w
                * (albedo * diffuse + scene.specular.rgb * highlight);
    pixel = vec4(ambient + direct, 1.0);
}
