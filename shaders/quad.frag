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
    vec3 bloom = vec3(0.0);
    const int N = 12;
    for (int i = 0; i < N; ++i) {
        float ang = float(i) * 2.39996323;
        float rad = (float(i) + 1.0) / float(N);
        vec2 off = vec2(cos(ang), sin(ang)) * rad * 18.0 * uTexel;
        bloom += max(texture(uScene, vUV + off).rgb - 0.9, 0.0);
    }
    bloom /= float(N);

    color += bloom * 0.4;
    color *= uExposure;

    color = aces(color);
    color = pow(color, vec3(1.0 / 2.2));

    // Subtle vignette.
    vec2 q = vUV - 0.5;
    color *= 1.0 - 0.28 * dot(q, q);

    FragColor = vec4(color, 1.0);
}
