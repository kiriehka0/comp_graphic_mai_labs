#version 450
layout(location=0) in vec3 localPosition;
layout(location=0) out vec4 pixel;
void main() {
    vec3 normal = normalize(cross(dFdx(localPosition), dFdy(localPosition)));
    if (dot(normal, localPosition) < 0.0) normal = -normal;
    float light = max(dot(normal, normalize(vec3(-0.5, 0.8, 1.0))), 0.0);
    pixel = vec4(vec3(0.16, 0.53, 0.78) * (0.24 + 0.76 * light), 1.0);
}
