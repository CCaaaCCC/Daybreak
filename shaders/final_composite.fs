#version 330 core
out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D sceneTexture;
uniform sampler2D bloomTexture;
uniform float exposure;
uniform float bloomStrength;
uniform float lightningIntensity;  // 0..1, rain weather only

void main()
{
    vec3 hdrColor = texture(sceneTexture, TexCoords).rgb;
    vec3 bloomColor = texture(bloomTexture, TexCoords).rgb;

    // 叠加bloom效果
    hdrColor += bloomColor * bloomStrength;

    // 闪电闪白：冷白色叠加，在色调映射前应用
    hdrColor += vec3(0.9, 0.95, 1.0) * lightningIntensity * 2.0;

    // 色调映射 (Reinhard)
    vec3 mapped = hdrColor / (hdrColor + vec3(1.0));

    // Gamma校正
    mapped = pow(mapped, vec3(1.0 / 2.2));

    FragColor = vec4(mapped, 1.0);
}
