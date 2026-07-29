#version 330 core
out vec4 FragColor;

in vec3 WorldPos;
in vec3 ViewDir;

uniform vec3 skyTopColor;
uniform vec3 skyBottomColor;
uniform vec3 fogColor;
uniform float fogDensity;
uniform float time;
uniform vec3 viewPos;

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

void main() {
    vec2 uv = WorldPos.xz;

    // 程序化波浪：随时间漂移的两倍频程噪声
    float wave = noise(uv * 4.0 + vec2(time * 0.5, 0.0)) * 0.5
               + noise(uv * 8.0 - vec2(time * 0.3, 0.0)) * 0.25;

    // 扰动表面法线用于反射
    vec3 normal = normalize(vec3(
        (noise(uv * 4.0 + vec2(time, 0.0)) - 0.5) * 0.3,
        1.0,
        (noise(uv * 4.0 + vec2(0.0, time)) - 0.5) * 0.3
    ));

    // 绕扰动法线反射视线方向，采样天空渐变
    vec3 reflectDir = reflect(-ViewDir, normal);
    float skyT = clamp(reflectDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 reflectColor = mix(skyBottomColor, skyTopColor, skyT);

    // 菲涅耳效应：掠射角反射更强，正面显示水体颜色
    float fresnel = pow(1.0 - max(dot(ViewDir, normal), 0.0), 3.0);
    fresnel = mix(0.1, 1.0, fresnel);

    // 深青色水体颜色
    vec3 waterColor = vec3(0.05, 0.2, 0.28);

    vec3 finalColor = mix(waterColor, reflectColor, fresnel);

    // Specular highlight from wave crests
    finalColor += vec3(0.8, 0.9, 1.0) * pow(max(wave, 0.0), 4.0) * 0.3;

    // Distance fog
    float distance = length(viewPos - WorldPos);
    float fogFactor = 1.0 - exp(-fogDensity * distance);
    finalColor = mix(finalColor, fogColor, clamp(fogFactor, 0.0, 1.0));

    FragColor = vec4(finalColor, 0.85);
}
