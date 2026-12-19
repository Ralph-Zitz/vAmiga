#version 440

// Applies the effects that depend on the resolution of the window. Corresponds to
// fragment_main in Shaders.metal.

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

layout(binding = 1) uniform sampler2D picture;
layout(binding = 2) uniform sampler2D bloomPicture;
layout(binding = 3) uniform sampler2D mask;
layout(std140, binding = 4) uniform Uniforms {
    vec2 disalignment;
    float dimming;              // Darkens the picture in pause mode
    int bloom;
    float bloomBrightness;
    float bloomWeight;
    int scanlineDistance;       // 0 = no superimposed scanlines
    float scanlineBrightness;
    float scanlineWeight;
    int dotMask;
};

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = texture(picture, uv).rgb;

    if (disalignment != vec2(0.0)) {
        color.r = texture(picture, uv + disalignment).r;
        color.b = texture(picture, uv - disalignment).b;
    }
    if (bloom != 0) {
        vec3 glow = texture(bloomPicture, uv).rgb;
        color = min(color + pow(max(glow, vec3(1e-6)), vec3(bloomWeight)) * bloomBrightness, 1.0);
    }
    if (scanlineDistance > 1) {
        float dy = float(pixel.y % scanlineDistance) / float(scanlineDistance - 1) - 0.5;
        color *= max(1.0 - dy * dy * 24.0 * scanlineWeight, scanlineBrightness);
    }
    if (dotMask != 0) {
        vec3 dot = texelFetch(mask, pixel % textureSize(mask, 0), 0).rgb;
        vec3 range = min(color, 1.0 - color);
        color += range * dot - range * 0.5 * (1.0 - dot);
    }
    result = vec4(color * dimming, 1.0);
}
