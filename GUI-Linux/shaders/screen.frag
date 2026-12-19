#version 440

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(binding = 1) uniform sampler2D picture;

void main()
{
    color = vec4(texture(picture, uv).rgb, 1.0);
}
