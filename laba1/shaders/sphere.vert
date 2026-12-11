#version 450
layout(location=0) in vec3 position;
layout(push_constant) uniform Transform { mat4 mvp; } transform;
layout(location=0) out vec3 localPosition;
void main() {
    localPosition = position;
    gl_Position = transform.mvp * vec4(position, 1.0);
}
