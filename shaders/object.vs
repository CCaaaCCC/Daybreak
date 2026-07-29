#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;

out VS_OUT {
    vec3 FragPos;
    vec3 Normal;
    vec2 TexCoords;
    float Height;
    vec4 FragPosLightSpace;
} vs_out;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat4 lightSpaceMatrix;

// 噪声生成的散列函数
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

// 2D 噪声函数
float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    
    // 四个角
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    
    // 平滑插值
    vec2 u = f * f * (3.0 - 2.0 * f);
    
    return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}

// 分形布朗运动（多倍频程）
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

// 计算高度位移
float getHeight(vec2 pos) {
    return fbm(pos * 0.1) * 3.0; // 缩放与振幅
}

void main()
{
    vec3 pos = aPos;
    
    // 基于世界位置应用高度位移
    float height = getHeight(pos.xz);
    pos.y += height;
    
    // 使用有限差分计算法线
    float epsilon = 0.1;
    float hL = getHeight(pos.xz - vec2(epsilon, 0.0));
    float hR = getHeight(pos.xz + vec2(epsilon, 0.0));
    float hD = getHeight(pos.xz - vec2(0.0, epsilon));
    float hU = getHeight(pos.xz + vec2(0.0, epsilon));
    
    vec3 calcNormal = normalize(vec3(hL - hR, 2.0 * epsilon, hD - hU));
    
    vs_out.FragPos = vec3(model * vec4(pos, 1.0));
    vs_out.Normal = normalize(mat3(transpose(inverse(model))) * calcNormal);
    vs_out.TexCoords = aTexCoords;
    vs_out.Height = height;
    vs_out.FragPosLightSpace = lightSpaceMatrix * vec4(vs_out.FragPos, 1.0);

    gl_Position = projection * view * model * vec4(pos, 1.0);
}
