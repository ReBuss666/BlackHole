#version 330 core

in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform vec2  uTexel;
uniform float uExposure;

vec3 aces(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 color = texture(uScene, vUV).rgb;

    // Cheap disc-shaped bloom around the brightest parts.
    const vec2 kBloomOffsets[12] = vec2[12](
        vec2( 1.000000,  0.000000) * (1.0 / 12.0),
        vec2(-0.737369,  0.675490) * (2.0 / 12.0),
        vec2( 0.087499, -0.996165) * (3.0 / 12.0),
        vec2( 0.608351,  0.793668) * (4.0 / 12.0),
        vec2(-0.984685, -0.174345) * (5.0 / 12.0),
        vec2( 0.843854, -0.536573) * (6.0 / 12.0),
        vec2(-0.259827,  0.965655) * (7.0 / 12.0),
        vec2(-0.461036, -0.887381) * (8.0 / 12.0),
        vec2( 0.939523,  0.342486) * (9.0 / 12.0),
        vec2(-0.924584,  0.380979) * (10.0 / 12.0),
        vec2( 0.424163, -0.905586) * (11.0 / 12.0),
        vec2( 0.298734,  0.954336) * (12.0 / 12.0)
    );
    vec3 bloom = vec3(0.0);
    for (int i = 0; i < 12; ++i) {
        vec2 off = kBloomOffsets[i] * 18.0 * uTexel;
        bloom += max(texture(uScene, vUV + off).rgb - 0.9, 0.0);
    }
    bloom *= (1.0 / 12.0);

    color += bloom * 0.4;
    color *= uExposure;

    color = aces(color);
    color = pow(color, vec3(1.0 / 2.2));

    // Subtle vignette.
    vec2 q = vUV - 0.5;
    color *= 1.0 - 0.28 * dot(q, q);

    FragColor = vec4(color, 1.0);
}
