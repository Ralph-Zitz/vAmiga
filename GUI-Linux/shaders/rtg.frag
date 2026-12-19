#version 440

// Scales the picture of the graphics card to the size of the window.

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;

layout(binding = 1) uniform sampler2D picture;
layout(std140, binding = 2) uniform Uniforms {
    vec2 size;              // Size of the picture
    vec2 target;            // Size of the window
    float dimming;          // Darkens the picture in pause mode
};

// Enlarged pixels stay sharp. Only their edges are blended, so that all of them
// seem to have the same size
vec3 sharp(vec2 pos, vec2 zoom)
{
    vec2 base = floor(pos - 0.5) + 0.5;
    vec2 blend = clamp((pos - base - 0.5) * zoom + 0.5, 0.0, 1.0);
    return texture(picture, (base + blend) / size).rgb;
}

void main()
{
    vec2 footprint = size / target;             // Size of a window pixel
    vec2 pos = uv * size, zoom = max(1.0 / footprint, 1.0);

    // Average over all covered pixels if the picture is reduced
    ivec2 taps = clamp(ivec2(ceil(footprint - 0.001)), ivec2(1), ivec2(8));
    vec3 sum = vec3(0.0);
    for (int y = 0; y < taps.y; y++) {
        for (int x = 0; x < taps.x; x++) {
            vec2 offset = (vec2(x, y) + 0.5) / vec2(taps) - 0.5;
            sum += sharp(pos + offset * max(footprint, 1.0) * vec2(greaterThan(taps, ivec2(1))), zoom);
        }
    }
    result = vec4(sum / float(taps.x * taps.y) * dimming, 1.0);
}
