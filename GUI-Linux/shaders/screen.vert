#version 440

layout(std140, binding = 0) uniform Uniforms {
    mat4 correction;
    vec4 rect;      // Visible part of the texture (x, y, width, height)
};
layout(location = 0) out vec2 uv;

void main()
{
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    uv = rect.xy + corner * rect.zw;
    gl_Position = correction * vec4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, 0.0, 1.0);
}
