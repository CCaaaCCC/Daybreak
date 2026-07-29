#version 330 core
out vec4 FragColor;

in VS_OUT {
    vec3 FragPos;
    vec3 Normal;
    vec2 TexCoords;
    float Height;
    vec4 FragPosLightSpace;
} fs_in;

// 方向光（太阳）参数
uniform vec3 lightDir;      // 指向光源的方向（CPU 上已归一化）
uniform vec3 lightColor;    // CPU 上已融入光照强度
uniform vec3 viewPos;

// 雾效参数
uniform vec3 fogColor;
uniform float fogDensity;

// 阴影映射
uniform sampler2D shadowMap;

// 积雪累积（仅下雪天气）
uniform float snowAccumulation;  // 0..1
uniform int   weatherType;       // 0 晴，1 雨，2 雪

// 返回 1.0 表示在阴影中，0.0 表示被照亮（采用 PCF 3x3 柔化）
float ShadowCalculation(vec4 fragPosLightSpace, vec3 normal, vec3 lightDirNorm) {
    // 透视除法 -> NDC
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    // 超出视锥体 -> 无阴影
    if (projCoords.z > 1.0) return 0.0;

    float currentDepth = projCoords.z;
    // 偏移量以消除阴影痤疮；表面背向光线时增大
    float bias = max(0.005 * (1.0 - dot(normal, lightDirNorm)), 0.0005);

    // PCF 3x3
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(shadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    shadow /= 9.0;
    return shadow;
}

// 程序化纹理的散列函数
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

// 草地纹理的 2D 噪声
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

// 程序化草地纹理
vec3 getGrassColor(vec2 uv, float height) {
    // 基础草地颜色
    vec3 grassDark = vec3(0.2, 0.4, 0.1);   // 深绿
    vec3 grassLight = vec3(0.3, 0.5, 0.2);  // 浅绿
    vec3 grassYellow = vec3(0.4, 0.45, 0.15); // 黄绿（高海拔区域）
    
    // 使用多层噪声创建草地纹理
    float n1 = noise(uv * 8.0);
    float n2 = noise(uv * 16.0) * 0.5;
    float n3 = noise(uv * 32.0) * 0.25;
    float grassNoise = n1 + n2 + n3;
    
    // 基于噪声混合草地颜色
    vec3 grassColor = mix(grassDark, grassLight, grassNoise);
    
    // 高海拔区域添加黄色调
    float heightFactor = smoothstep(1.0, 2.5, height);
    grassColor = mix(grassColor, grassYellow, heightFactor * 0.6);
    
    // 添加一些变化
    grassColor *= 0.9 + 0.1 * noise(uv * 64.0);
    
    return grassColor;
}

void main()
{
    vec3 norm = normalize(fs_in.Normal);
    vec3 lightDirection = normalize(lightDir);

    // 使用程序化草地颜色而非 uniform objectColor
    vec3 baseColor = getGrassColor(fs_in.TexCoords * 10.0, fs_in.Height);

    // 高地积雪累积（仅下雪天气）
    if (weatherType == 2 && fs_in.Height > 1.0) {
        float snowFactor = smoothstep(1.0, 2.5, fs_in.Height) * snowAccumulation;
        vec3 snowColor = vec3(0.95, 0.97, 1.0);
        baseColor = mix(baseColor, snowColor, snowFactor);
    }

    // 环境光（钳制到较小最小值，使地形在夜晚隐约可见）
    float ambientStrength = 0.15;
    vec3 ambient = max(ambientStrength * lightColor, vec3(0.03));

    // 漫反射
    float diff = max(dot(norm, lightDirection), 0.0);
    vec3 diffuse = diff * lightColor;

    // 镜面反射
    float specularStrength = 0.5;
    vec3 viewDir = normalize(viewPos - fs_in.FragPos);
    vec3 reflectDir = reflect(-lightDirection, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 32);
    vec3 specular = specularStrength * spec * lightColor;

    // 阴影：仅漫反射和镜面反射变暗，环境光保持不变
    float shadow = ShadowCalculation(fs_in.FragPosLightSpace, norm, lightDirection);
    diffuse  *= (1.0 - shadow);
    specular *= (1.0 - shadow);

    vec3 result = (ambient + diffuse + specular) * baseColor;
    
    // 应用雾效
    float distance = length(viewPos - fs_in.FragPos);
    float fogFactor = 1.0 - clamp(exp(-fogDensity * distance), 0.0, 1.0);
    result = mix(result, fogColor, fogFactor);
    
    FragColor = vec4(result, 1.0);
}
