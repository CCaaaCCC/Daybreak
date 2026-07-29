#version 330 core
out vec4 FragColor;

in vec3 LocalPos;

uniform vec3 topColor;
uniform vec3 bottomColor;
uniform float timeOfDay;

// 用于生成星星的散列函数
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// 2D 值噪声（与 object.fs 中的 noise() 独立）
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

// 4 倍频程 FBM
float fbm(vec2 p) {
    float value = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    for (int i = 0; i < 4; i++) {
        value += amp * noise(p * freq);
        freq *= 2.0;
        amp *= 0.5;
    }
    return value;
}

uniform float cloudDensity;  // 从 main.cpp 设置，0..1

void main()
{
    // 将垂直位置归一化到 [0, 1] 用于渐变插值
    float t = clamp(LocalPos.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 col = mix(bottomColor, topColor, t);
    
    // 计算太阳和月亮方向
    vec3 sunDir = normalize(vec3(sin(timeOfDay), cos(timeOfDay), 0.0));
    vec3 moonDir = -sunDir;
    float sunHeight = cos(timeOfDay); // -1 to 1
    
    vec3 viewDir = normalize(LocalPos);
    
    // ===== SUN =====
    // Only show sun when above horizon
    if (sunHeight > 0.0) {
        float sunDot = dot(viewDir, sunDir);
        // Sun disk with soft edge
        float sunDisk = smoothstep(0.9995, 0.9999, sunDot);
        // Sun glow (larger, softer)
        float sunGlow = smoothstep(0.98, 0.999, sunDot);
        
        vec3 sunColor = vec3(1.0, 0.95, 0.8); // Warm yellow-white
        vec3 glowColor = vec3(1.0, 0.8, 0.5); // Orange glow
        
        col += sunColor * sunDisk * 2.0; // Bright sun
        col += glowColor * sunGlow * 0.3; // Soft glow
    }
    
    // ===== MOON =====
    // Only show moon when sun is below horizon
    if (sunHeight < 0.0) {
        float moonDot = dot(viewDir, moonDir);
        float moonDisk = smoothstep(0.9990, 0.9995, moonDot);
        float moonGlow = smoothstep(0.97, 0.995, moonDot);
        
        vec3 moonColor = vec3(0.9, 0.9, 1.0); // Silver-white
        vec3 moonGlowColor = vec3(0.7, 0.75, 0.9); // Blue-white glow
        
        col += moonColor * moonDisk * 1.5;
        col += moonGlowColor * moonGlow * 0.15;
    }
    
    // ===== STARS =====
    // Only show stars at night (when sun is below horizon)
    if (sunHeight < 0.1 && LocalPos.y > 0.0) {
        // Project direction to 2D for star pattern
        vec2 starUV = viewDir.xz / (viewDir.y + 0.001) * 10.0;

        // Generate star pattern
        vec2 cell = floor(starUV);
        vec2 local = fract(starUV) - 0.5;

        float starValue = hash(cell);

        // Only some cells have stars (sparse distribution)
        if (starValue > 0.95) {
            // Star position within cell
            vec2 starPos = vec2(hash(cell + 1.0), hash(cell + 2.0)) - 0.5;
            float dist = length(local - starPos);

            // Star size varies
            float starSize = 0.05 + hash(cell + 3.0) * 0.05;
            float star = smoothstep(starSize, 0.0, dist);

            // Twinkling effect
            float twinkle = 0.7 + 0.3 * sin(timeOfDay * 10.0 + starValue * 100.0);

            // Fade stars based on sun height (more visible at night)
            float starVisibility = clamp(-sunHeight * 2.0, 0.0, 1.0);

            vec3 starColor = vec3(0.9, 0.95, 1.0); // Slightly blue-white
            col += starColor * star * twinkle * starVisibility * 0.8;
        }
    }

    // ===== CLOUDS =====
    // Render clouds only in the upper hemisphere
    if (LocalPos.y > 0.05) {
        vec3 cloudDir = normalize(LocalPos);
        // Project to 2D, scale to taste; divide by (y + eps) to avoid divergence
        vec2 cloudUV = cloudDir.xz / (cloudDir.y + 0.1) * 2.0;
        // Drift slowly over time (timeOfDay advances ~0.3 rad/s)
        cloudUV += vec2(timeOfDay * 0.05, 0.0);

        // FBM with 4 octaves for cloud shape
        float cloudNoise = fbm(cloudUV);

        // Threshold the FBM to form distinct cloud shapes with soft edges
        float cloudShape = smoothstep(0.4, 0.7, cloudNoise);

        // Cloud color depends on time of day
        float aboveHorizon = max(sunHeight, 0.0);
        float glow = max(0.0, 1.0 - abs(sunHeight) * 2.0);

        // Day: white; night: dark grey; sunset: pink-orange tint
        vec3 cloudColor = mix(vec3(0.15, 0.15, 0.2), vec3(1.0, 1.0, 1.0), aboveHorizon);
        cloudColor = mix(cloudColor, vec3(1.0, 0.6, 0.4), glow * 0.5);

        // Fade clouds near the horizon (cloudDir.y small) to avoid stretching
        float horizonFade = smoothstep(0.05, 0.3, cloudDir.y);

        col = mix(col, cloudColor, cloudShape * cloudDensity * horizonFade);
    }

    FragColor = vec4(col, 1.0);
}
