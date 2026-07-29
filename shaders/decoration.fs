#version 330 core
out vec4 FragColor;

in VS_OUT {
    vec3 FragPos;
    vec3 Normal;
    vec2 TexCoords;
    vec4 FragPosLightSpace;
} fs_in;

uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 viewPos;
uniform vec3 objectColor;

// 纹理贴图
uniform bool hasDiffuseMap;
uniform sampler2D diffuseMap;
uniform bool hasNormalMap;
uniform sampler2D normalMap;

// 雾效参数
uniform vec3 fogColor;
uniform float fogDensity;

// 阴影映射
uniform sampler2D shadowMap;

// 返回 1.0 表示在阴影中，0.0 表示被照亮（采用 PCF 3x3 柔化）
float ShadowCalculation(vec4 fragPosLightSpace, vec3 normal, vec3 lightDirNorm) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0) return 0.0;
    float currentDepth = projCoords.z;
    float bias = max(0.005 * (1.0 - dot(normal, lightDirNorm)), 0.0005);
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

// 基于屏幕空间偏导数重建 TBN，无需顶点切线
vec3 getNormal() {
    vec3 N = normalize(fs_in.Normal);
    if (!hasNormalMap) return N;

    vec3 Q1 = dFdx(fs_in.FragPos);
    vec3 Q2 = dFdy(fs_in.FragPos);
    vec2 st1 = dFdx(fs_in.TexCoords);
    vec2 st2 = dFdy(fs_in.TexCoords);

    vec3 T = normalize(Q1 * st2.t - Q2 * st1.t);
    vec3 B = -normalize(cross(N, T));
    mat3 TBN = mat3(T, B, N);

    vec3 normal = texture(normalMap, fs_in.TexCoords).rgb;
    normal = normalize(normal * 2.0 - 1.0);

    // Kenney 资源通常无 normalMap；若发现凹凸反向，取消下面注释
    // normal.y = -normal.y;

    return normalize(TBN * normal);
}

void main() {
    vec3 norm = getNormal();
    vec3 lightDirNorm = normalize(lightDir);

    // 环境光（保持最低亮度以便装饰物在深夜可见）
    float ambientStrength = 0.3;
    vec3 ambient = max(ambientStrength * lightColor, vec3(0.03));

    // 漫反射
    float diff = max(dot(norm, lightDirNorm), 0.0);
    vec3 diffuse = diff * lightColor;

    // 镜面反射
    float specularStrength = 0.5;
    vec3 viewDir = normalize(viewPos - fs_in.FragPos);
    vec3 reflectDir = reflect(-lightDirNorm, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 32);
    vec3 specular = specularStrength * spec * lightColor;

    // 阴影：仅漫反射和镜面反射变暗，环境光保持不变
    float shadow = ShadowCalculation(fs_in.FragPosLightSpace, norm, lightDirNorm);
    diffuse  *= (1.0 - shadow);
    specular *= (1.0 - shadow);

    // 从纹理或 uniform 获取基础颜色
    vec3 baseColor = objectColor;
    if (hasDiffuseMap) {
        vec4 texColor = texture(diffuseMap, fs_in.TexCoords);
        if (texColor.a < 0.5) discard;  // 处理树叶等透明贴图
        baseColor = texColor.rgb;
    }

    vec3 result = (ambient + diffuse + specular) * baseColor;

    // 应用雾效
    float distance = length(viewPos - fs_in.FragPos);
    float fogFactor = 1.0 - exp(-fogDensity * distance);
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    result = mix(result, fogColor, fogFactor);

    FragColor = vec4(result, 1.0);
}
