#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 model;
uniform mat4 lightSpaceMatrix;
uniform bool isTerrain;  // 地形需要 getHeight() 位移，装饰物不需要

// 散列函数（必须与 object.vs 匹配，使地形深度与颜色通道一致）
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}

float fbm(vec2 p) {
    float value = 0.0;
    float amplitude = 0.5;
    float frequency = 1.0;
    for (int i = 0; i < 4; i++) {
        value += amplitude * noise(p * frequency);
        frequency *= 2.0;
        amplitude *= 0.5;
    }
    return value;
}

float getHeight(vec2 pos) {
    return fbm(pos * 0.1) * 3.0;
}

void main() {
    vec3 pos = aPos;
    if (isTerrain) {
        pos.y += getHeight(pos.xz);
    }
    gl_Position = lightSpaceMatrix * model * vec4(pos, 1.0);
}
