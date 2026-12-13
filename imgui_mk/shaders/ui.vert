#version 450
layout(push_constant) uniform Transform { vec2 scale; vec2 translate; } ui;
layout(location=0) in vec2 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 color;
layout(location=0) out vec2 texCoord;
layout(location=1) out vec4 tint;
void main() {
    gl_Position = vec4(pos * ui.scale + ui.translate, 0, 1);
    texCoord = uv;
    tint = color;
}
