# 动态天气系统完善计划

> 创建时间：2026-07-08
> 目标：修复未启用的 Bloom/ImGui，加入阴影、水面反射、动态云层、雷电雨雪细节、程序化声音

---

## 一、当前状态分析

### 已实现且工作良好的功能
- 昼夜循环：`main.cpp:computeSkyState()` 计算光照方向/颜色/天空渐变
- 程序化天空盒：`skybox.fs` 含渐变 + 星空 + 太阳/月亮圆盘
- FBM 地形：`object.vs` 顶点位移 + `object.fs` 程序化草地纹理
- 冯氏光照 + 指数雾：`object.fs` / `decoration.fs`
- 雨雪粒子：`ParticleSystem.cpp`，5000 粒子，GL_POINTS 渲染
- 装饰物：树干（圆柱）+ 树冠（圆锥）+ 岩石（icosphere），20 树 + 30 岩石
- 后处理基础设施：HDR FBO + Bloom ping-pong FBO + 全屏 quad VAO **已创建但未启用**

### 关键问题：两处"代码已写但未接入渲染循环"的半成品
1. **Bloom 后处理完全未启用**：`main.cpp:638-643` 当前只是 `glBlitFramebuffer` 把 HDR FBO 直接复制到默认帧缓冲，注释还写着 `"Diagnostic: blit FBO to default framebuffer"`。`brightnessShader/blurShader/finalShader` 全部未调用，`bloomStrength/brightnessThreshold` 变量定义了但未使用，`weight[5]` 数组从未设置（与 ai-context.md 第 7.4 节描述不符）。
2. **ImGui 调试面板完全未渲染**：`main.cpp:312-317` 初始化了 ImGui，但渲染循环里没有 `ImGui_ImplOpenGL3_NewFrame() / NewFrame() / Render()` 等调用。ai-context.md 第 1/5 节描述的"时间滑块、天气下拉框、Bloom 开关、FPS 显示"全部不可见。

### 完全缺失的功能
阴影、水面、云层、雷电、雨滴溅射、雪花积累、声音。

---

## 二、用户确认的需求范围

| 模块 | 选择 |
|------|------|
| 修复未启用功能 | Bloom 后处理 + ImGui 调试面板 |
| 视觉真实感提升 | 动态云层 + 水面反射 + 阴影映射 + 雷电与雨雪细节（全选） |
| 声音 | 程序化合成（雨声 + 风声 + 雷声），用 miniaudio 库 |
| 推进方式 | 全部一次做完 |

---

## 三、实施计划

按依赖关系分为 7 个阶段。每个阶段完成后可单独编译验证。

### 阶段 1：启用 Bloom 后处理管线 + ImGui 面板（修复半成品）

#### 1.1 启用 Bloom 管线（修改 `main.cpp` 渲染循环 L638-643）

**删除**当前 `glBlitFramebuffer` 诊断代码，**替换为**完整的 Bloom 三步管线：

```cpp
// ----- 2. Bloom post-processing -----
// Step 1: brightness extraction -> pingpongFBO[0]
glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[0]);
glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
glClear(GL_COLOR_BUFFER_BIT);
brightnessShader.use();
glActiveTexture(GL_TEXTURE0);
glBindTexture(GL_TEXTURE_2D, screenTexture);
brightnessShader.setInt("sceneTexture", 0);
brightnessShader.setFloat("brightnessThreshold", brightnessThreshold);
renderQuad();  // 抽取一个 renderQuad() 辅助函数

// Step 2: ping-pong blur (10 iterations)
bool horizontal = true;
bool firstIteration = true;
blurShader.use();
for (unsigned int i = 0; i < blurAmount; ++i) {
    glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[horizontal]);
    blurShader.setInt("horizontal", horizontal);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,
        firstIteration ? pingpongColorbuffers[0] : pingpongColorbuffers[!horizontal]);
    blurShader.setInt("image", 0);
    renderQuad();
    horizontal = !horizontal;
    firstIteration = false;
}

// Step 3: final composite to default framebuffer
glBindFramebuffer(GL_FRAMEBUFFER, 0);
glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
finalShader.use();
glActiveTexture(GL_TEXTURE0);
glBindTexture(GL_TEXTURE_2D, screenTexture);
finalShader.setInt("sceneTexture", 0);
glActiveTexture(GL_TEXTURE1);
glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[!horizontal]);
finalShader.setInt("bloomTexture", 1);
finalShader.setFloat("exposure", 1.0f);
finalShader.setFloat("bloomStrength", bloomEnabled ? bloomStrength : 0.0f);
renderQuad();
```

**辅助函数**（在 main.cpp 中添加）：
```cpp
void renderQuad() {
    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}
```

**注意**：`renderQuad` 需要访问 `quadVAO`，应把 `quadVAO` 提升为全局变量或在 main() 内部用 lambda。

#### 1.2 设置 blur weight[5] 数组（一次性，在渲染循环外）

在 main.cpp 中 `blurShader` 创建后添加：
```cpp
float blurWeights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };
blurShader.use();
for (int i = 0; i < 5; ++i) {
    std::string name = "weight[" + std::to_string(i) + "]";
    blurShader.setFloat(name, blurWeights[i]);
}
```

注意：`Shader.h` 没有 `setFloatArray` 方法，所以用循环逐个设置。这是 ai-context.md 第 7.4 节描述但代码中缺失的部分。

#### 1.3 启用 ImGui 渲染（修改 `main.cpp` 渲染循环）

在 final composite 之后、`glfwSwapBuffers` 之前添加：
```cpp
// ----- 3. ImGui render -----
ImGui_ImplOpenGL3_NewFrame();
ImGui_ImplGlfw_NewFrame();
ImGui::NewFrame();

ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
ImGui::SetNextWindowSize(ImVec2(280, 320), ImGuiCond_FirstUseEver);
ImGui::Begin("Weather System Debug");

ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
ImGui::Separator();

// Time of day
ImGui::SliderFloat("Time", &timeOfDay, 0.0f, 6.28318f);
ImGui::Checkbox("Pause Time", &timePaused);
ImGui::SliderFloat("Time Speed", (float*)&TIME_SPEED, 0.0f, 2.0f); // 需要 TIME_SPEED 改成非 const

// Weather
const char* weatherItems[] = { "Sunny", "Rain", "Snow" };
ImGui::Combo("Weather", &currentWeather, weatherItems, 3);

// Bloom
ImGui::Checkbox("Bloom", &bloomEnabled);
ImGui::SliderFloat("Bloom Strength", &bloomStrength, 0.0f, 2.0f);
ImGui::SliderFloat("Bloom Threshold", &brightnessThreshold, 0.0f, 2.0f);

ImGui::End();
ImGui::Render();
ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
```

**注意**：`TIME_SPEED` 当前是 `const float`，要改成非 const 才能在 ImGui 中调整。在 main.cpp L56 改为 `float TIME_SPEED = 0.3f;`。

---

### 阶段 2：阴影映射（Shadow Mapping）

#### 2.1 新建着色器文件

**`shaders/shadow_depth.vs`**（深度 pass 顶点着色器）：
```glsl
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 model;
uniform mat4 lightSpaceMatrix;

// 重要：地形高度位移必须与 object.vs 一致，否则阴影会与地形错位
float hash(vec2 p) { /* 与 object.vs 相同 */ }
float noise(vec2 p) { /* 与 object.vs 相同 */ }
float fbm(vec2 p) { /* 与 object.vs 相同 */ }
float getHeight(vec2 pos) { return fbm(pos * 0.1) * 3.0; }

void main() {
    vec3 pos = aPos;
    pos.y += getHeight(pos.xz);  // 地形需要位移；装饰物传入时 aPos.y 已经是相对高度，需要小心
    gl_Position = lightSpaceMatrix * model * vec4(pos, 1.0);
}
```

**重要决策**：地形和装饰物使用**同一个** shadow_depth.vs，但是地形需要应用 `getHeight()` 位移，而装饰物不需要。解决方案：
- 方案 A：传 `uniform bool isTerrain`，地形时位移，装饰物时不位移
- 方案 B：两个不同的着色器
- **选择方案 A**（更简单，只多一个 uniform）

**`shaders/shadow_depth.fs`**（深度 pass 片元着色器）：
```glsl
#version 330 core
void main() {
    // gl_FragDepth 自动写入
}
```

#### 2.2 修改 `object.fs` 和 `decoration.fs` 加入阴影计算

在两个 fs 中添加：
```glsl
uniform mat4 lightSpaceMatrix;
uniform sampler2D shadowMap;
in vec4 FragPosLightSpace;  // 由 vs 传入

float ShadowCalculation(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    if (projCoords.z > 1.0) return 0.0;
    float currentDepth = projCoords.z;
    float bias = max(0.005 * (1.0 - dot(normal, lightDir)), 0.0005);
    // PCF 3x3
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(shadowMap, 0);
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += currentDepth - bias > pcfDepth ? 1.0 : 0.0;
        }
    shadow /= 9.0;
    return shadow;
}
```

在 main() 中：`float shadow = ShadowCalculation(fs_in.FragPosLightSpace, norm, lightDirection);`
把 `diffuse` 和 `specular` 乘以 `(1.0 - shadow)`。

#### 2.3 修改 `object.vs` 和 `decoration.vs`

添加输出 `FragPosLightSpace`：
```glsl
uniform mat4 lightSpaceMatrix;
out vec4 FragPosLightSpace;
// 在 main() 中：
FragPosLightSpace = lightSpaceMatrix * vec4(vs_out.FragPos, 1.0);
```

注意：object.vs 已经计算了 `vs_out.FragPos`，decoration.vs 同样。直接复用。

#### 2.4 在 main.cpp 中创建阴影 FBO 和深度纹理

```cpp
const unsigned int SHADOW_WIDTH = 1024, SHADOW_HEIGHT = 1024;
unsigned int shadowFBO;
glGenFramebuffers(1, &shadowFBO);
unsigned int shadowMap;
glGenTextures(1, &shadowMap);
glBindTexture(GL_TEXTURE_2D, shadowMap);
glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT,
             0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap, 0);
glDrawBuffer(GL_NONE);
glReadBuffer(GL_NONE);
glBindFramebuffer(GL_FRAMEBUFFER, 0);
```

#### 2.5 在渲染循环中添加阴影 pass

在主场景渲染（L562 `glBindFramebuffer(GL_FRAMEBUFFER, framebuffer)`）之前：

```cpp
// ----- 0. Shadow pass -----
glm::mat4 lightProjection = glm::ortho(-35.0f, 35.0f, -35.0f, 35.0f, 0.1f, 100.0f);
glm::mat4 lightView = glm::lookAt(
    -sky.lightDir * 30.0f,  // 沿光照方向反向位置
    glm::vec3(0.0f),
    glm::vec3(0.0f, 1.0f, 0.0f)
);
glm::mat4 lightSpaceMatrix = lightProjection * lightView;

glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
glClear(GL_DEPTH_BUFFER_BIT);
glEnable(GL_CULL_FACE);
glCullFace(GL_FRONT);  // 减少 peter panning

shadowDepthShader.use();
shadowDepthShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);

// 渲染地形
shadowDepthShader.setBool("isTerrain", true);
shadowDepthShader.setMat4("model", glm::mat4(1.0f));
glBindVertexArray(terrainVAO);
glDrawArrays(GL_TRIANGLES, 0, terrainVertexCount);

// 渲染装饰物
shadowDepthShader.setBool("isTerrain", false);
glBindVertexArray(trunkVAO);
for (auto& inst : treeInstances) {
    shadowDepthShader.setMat4("model", inst.model);
    glDrawArrays(GL_TRIANGLES, 0, trunkVertexCount);
}
// 同样处理 crownVAO 和 rockVAO

glCullFace(GL_BACK);
glBindFramebuffer(GL_FRAMEBUFFER, 0);
glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);
```

#### 2.6 主场景着色器绑定 shadowMap

在 `objectShader.use()` 之后：
```cpp
objectShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
glActiveTexture(GL_TEXTURE3);
glBindTexture(GL_TEXTURE_2D, shadowMap);
objectShader.setInt("shadowMap", 3);
```
对 `decorationShader` 同样处理。

#### 2.7 Shader.h 需要新增 setter

`Shader.h` 当前没有 `setBool`、`setVec4`、`setFloatArray`。检查发现 `setBool` 已存在（L83）。**无需修改 Shader.h**。

---

### 阶段 3：动态云层（修改 skybox.fs）

#### 3.1 在 skybox.fs 中加入云层计算

在 `void main()` 末尾、`FragColor` 之前添加：

```glsl
// ===== CLOUDS =====
if (LocalPos.y > 0.0) {
    vec3 cloudDir = normalize(LocalPos);
    // 用 FBM 噪声生成云层（4D：3D 空间 + 时间偏移）
    vec2 cloudUV = cloudDir.xz / (cloudDir.y + 0.1) * 2.0;
    cloudUV += vec2(timeOfDay * 0.02, 0.0);  // 缓慢飘动
    
    // FBM 4 octaves
    float cloudNoise = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    for (int i = 0; i < 4; i++) {
        cloudNoise += amp * noise(cloudUV * freq);
        freq *= 2.0;
        amp *= 0.5;
    }
    
    // 阈值生成云朵形状
    float cloudShape = smoothstep(0.4, 0.7, cloudNoise);
    
    // 云层颜色随昼夜变化
    vec3 cloudColor = mix(vec3(0.3, 0.3, 0.35), vec3(1.0, 1.0, 1.0), aboveHorizon);
    // 黄昏时云层变粉橙
    cloudColor = mix(cloudColor, vec3(1.0, 0.6, 0.4), glow * 0.5);
    // 夜晚云层变深灰
    cloudColor = mix(cloudColor, vec3(0.15, 0.15, 0.2), max(-sunHeight, 0.0));
    
    col = mix(col, cloudColor, cloudShape * 0.7);
}
```

**注意**：skybox.fs 已有 `hash()` 但没有 `noise()`，需要在 skybox.fs 中添加 `noise()` 函数（与 object.fs 中的实现相同，相互独立）。

#### 3.2 云层密度 uniform（可选）

加 `uniform float cloudDensity = 0.7;`，让 ImGui 可调。把上面的 `* 0.7` 改成 `* cloudDensity`。

---

### 阶段 4：水面反射

#### 4.1 决策：采用简化方案

完整平面反射需要把整个场景再渲染一次到反射 FBO（成本高）。**采用简化方案**：
- 水面着色器中只采样天空盒颜色作为反射（不反射地形/装饰物）
- 用程序化波纹扰动 UV
- 加菲涅尔效应（视角越平，反射越强）
- 加水下深度雾

这样不需要额外的反射 pass，成本极低。

#### 4.2 新建水面着色器

**`shaders/water.vs`**：
```glsl
#version 330 core
layout (location = 0) in vec3 aPos;
out vec3 WorldPos;
out vec3 ViewDir;
uniform mat4 model, view, projection;
uniform vec3 viewPos;
void main() {
    vec4 worldPos = model * vec4(aPos, 1.0);
    WorldPos = worldPos.xyz;
    ViewDir = normalize(viewPos - worldPos.xyz);
    gl_Position = projection * view * worldPos;
}
```

**`shaders/water.fs`**：
```glsl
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

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    float a = hash(i), b = hash(i + vec2(1, 0));
    float c = hash(i + vec2(0, 1)), d = hash(i + vec2(1, 1));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}

void main() {
    // 程序化波纹扰动
    vec2 uv = WorldPos.xz;
    float wave = noise(uv * 4.0 + time * 0.5) * 0.5
               + noise(uv * 8.0 - time * 0.3) * 0.25;
    
    // 反射方向（水面法线 + 波纹扰动）
    vec3 normal = normalize(vec3(
        (noise(uv * 4.0 + time) - 0.5) * 0.3,
        1.0,
        (noise(uv * 4.0 + vec2(time, 0.0)) - 0.5) * 0.3
    ));
    
    // 反射天空颜色（按视角方向插值天空顶/底色）
    vec3 reflectDir = reflect(-ViewDir, normal);
    float skyT = clamp(reflectDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 reflectColor = mix(skyBottomColor, skyTopColor, skyT);
    
    // 菲涅尔效应
    float fresnel = pow(1.0 - max(dot(ViewDir, normal), 0.0), 3.0);
    fresnel = mix(0.1, 1.0, fresnel);  // 最小 0.1 反射
    
    // 水基色（深蓝绿）
    vec3 waterColor = vec3(0.1, 0.25, 0.3);
    
    vec3 finalColor = mix(waterColor, reflectColor, fresnel);
    
    // 加波纹高光
    finalColor += vec3(0.8, 0.9, 1.0) * pow(wave, 4.0) * 0.3;
    
    // 雾
    float distance = length(viewPos - WorldPos);
    float fogFactor = 1.0 - exp(-fogDensity * distance);
    finalColor = mix(finalColor, fogColor, clamp(fogFactor, 0.0, 1.0));
    
    FragColor = vec4(finalColor, 0.85);  // 半透明
}
```

#### 4.3 在 main.cpp 中添加水面几何体和 VAO

```cpp
// 水面：30x20 平面，位于 (-10, -0.5, 5)
std::vector<float> waterVerts;
float waterSize = 30.0f, waterDepth = 20.0f;
float waterY = -0.5f;
for (int i = 0; i < 1; i++) {
    // 简单四边形
    float x0 = -waterSize * 0.5f, x1 = waterSize * 0.5f;
    float z0 = -waterDepth * 0.5f, z1 = waterDepth * 0.5f;
    // 两个三角形，6 顶点，pos(3) + normal(3) + uv(2)
    // ... 省略具体代码
}
// 创建 waterVAO/VBO，setup 与 terrain 类似
// 创建 waterShader
```

#### 4.4 在渲染循环中绘制水面

在装饰物之前、地形之后：
```cpp
waterShader.use();
waterShader.setMat4("view", view);
waterShader.setMat4("projection", projection);
waterShader.setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(-10.0f, waterY, 5.0f)));
waterShader.setVec3("skyTopColor", sky.skyTop);
waterShader.setVec3("skyBottomColor", sky.skyBottom);
waterShader.setVec3("fogColor", sky.skyBottom);
waterShader.setFloat("fogDensity", 0.02f);
waterShader.setVec3("viewPos", camera.Position);
waterShader.setFloat("time", currentFrame);
glBindVertexArray(waterVAO);
glDrawArrays(GL_TRIANGLES, 0, waterVertexCount);
```

---

### 阶段 5：雷电与雨雪细节

#### 5.1 雷电触发系统（修改 main.cpp）

新增全局状态：
```cpp
float lightningIntensity = 0.0f;     // 当前闪电强度 0..1
float lightningTime = 0.0f;          // 距离上次闪电的秒数
float nextLightningAt = 5.0f + (rand() % 1000) / 100.0f;  // 下次闪电的随机时间
std::mt19937 lightningRng(12345);
std::uniform_real_distribution<float> lightningDist(3.0f, 10.0f);
```

在渲染循环中：
```cpp
if (currentWeather == 1) {  // 雨天
    lightningTime += deltaTime;
    if (lightningTime > nextLightningAt) {
        lightningIntensity = 1.0f;
        lightningTime = 0.0f;
        nextLightningAt = lightningDist(lightningRng);
        // 触发雷声音效（延迟 0.5-2 秒，由 AudioEngine 处理）
        audioEngine.triggerThunder(lightningDist2(rng));
    }
    lightningIntensity *= exp(-deltaTime * 4.0f);  // 快速衰减
}
```

#### 5.2 修改 final_composite.fs 加入雷电白光

```glsl
uniform float lightningIntensity;

void main() {
    vec3 hdrColor = texture(sceneTexture, TexCoords).rgb;
    vec3 bloomColor = texture(bloomTexture, TexCoords).rgb;
    hdrColor += bloomColor * bloomStrength;
    
    // 雷电白光叠加
    hdrColor += vec3(0.9, 0.95, 1.0) * lightningIntensity * 2.0;
    
    vec3 mapped = hdrColor / (hdrColor + vec3(1.0));
    mapped = pow(mapped, vec3(1.0 / 2.2));
    FragColor = vec4(mapped, 1.0);
}
```

在 main.cpp 中：`finalShader.setFloat("lightningIntensity", lightningIntensity);`

#### 5.3 雪花积累（修改 object.fs）

在 `object.fs` 添加：
```glsl
uniform float snowAccumulation;  // 0..1，由 main.cpp 累积
uniform int weatherType;

// 在 main() 中：
if (weatherType == 2 && fs_in.Height > 1.0) {
    float snowFactor = smoothstep(1.0, 2.5, fs_in.Height) * snowAccumulation;
    vec3 snowColor = vec3(0.95, 0.97, 1.0);
    baseColor = mix(baseColor, snowColor, snowFactor);
}
```

在 main.cpp 中维护：
```cpp
static float snowAccumulation = 0.0f;
if (currentWeather == 2) {
    snowAccumulation = std::min(1.0f, snowAccumulation + deltaTime * 0.05f);  // 20 秒满
} else {
    snowAccumulation = std::max(0.0f, snowAccumulation - deltaTime * 0.1f);  // 10 秒融
}
objectShader.setFloat("snowAccumulation", snowAccumulation);
objectShader.setInt("weatherType", currentWeather);
```

**注意**：object.fs 需要新增 `uniform int weatherType;`。

#### 5.4 雨滴溅射（修改 ParticleSystem）

在 `ParticleSystem.h` 中扩展 Particle：
```cpp
struct Particle {
    glm::vec3 Position;
    glm::vec3 Velocity;
    glm::vec4 Color;
    float Life;
    float Type;  // 0 = rain, 1 = snow, 2 = splash
};
```

在 `ParticleSystem.cpp` 的 `Update()` 中，雨滴落地时生成溅射粒子：
```cpp
if (p.Type < 0.5f && p.Position.y < 0.0f) {
    // 找一个死掉的 splash 粒子或预留几个 slot
    // 这里简化：直接 respawn 当前粒子为 splash 类型
    for (int s = 0; s < 4; s++) {
        // 从 particle 数组尾部找一个 splash slot
        // 或者预分配 20% 给 splash
    }
}
```

**决策**：为简化实现，预分配 500 个 splash 粒子 slot（共 5500 粒子）。在 `Init()` 中标记后 500 个为 splash，初始 life=0。雨滴落地时从 splash pool 找 life<=0 的，重置位置为撞击点并赋予向上+水平的随机速度。

#### 5.5 修改 particle.fs 渲染 splash

```glsl
if (Type > 1.5) {
    // splash: 小圆点
    float dist = length(coord);
    if (dist > 0.5) discard;
    FragColor = vec4(Color.rgb, Color.a * (1.0 - smoothstep(0.3, 0.5, dist)));
}
```

#### 5.6 雨天雾气增强

在 main.cpp 中：
```cpp
float currentFogDensity = (currentWeather == 1) ? 0.035f : 0.02f;
glm::vec3 currentFogColor = sky.skyBottom;
if (currentWeather == 1) currentFogColor = mix(currentFogColor, glm::vec3(0.4, 0.45, 0.5), 0.5);
objectShader.setFloat("fogDensity", currentFogDensity);
decorationShader.setFloat("fogDensity", currentFogDensity);
waterShader.setFloat("fogDensity", currentFogDensity);
```

---

### 阶段 6：程序化声音（miniaudio）

#### 6.1 集成 miniaudio 到 CMakeLists.txt

miniaudio 是 single-header 库，直接下载到项目中（不通过 FetchContent，因为只是一个文件）。**决策**：用 FetchContent 从 GitHub 拉取：

```cmake
# ---------- miniaudio ----------
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
)
FetchContent_MakeAvailable(miniaudio)
```

由于 miniaudio 是 header-only，只需要 include 它的目录。

#### 6.2 新建 AudioEngine 类

**`src/AudioEngine.h`**：
```cpp
#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    
    void setWeather(int weather);  // 0 sunny, 1 rain, 2 snow
    void triggerThunder(float delaySec);  // 雷电触发时调用
    void setVolume(float v);
    
private:
    ma_engine engine;
    ma_noise rainNoise;    // 白噪声
    ma_noise windNoise;    // 粉噪声
    ma_lpf rainFilter;     // 低通滤波器（雨声）
    ma_lpf windFilter;     // 低通滤波器（风声）
    // ...
    
    bool rainActive = false;
    bool windActive = false;
};

#endif
```

**`src/AudioEngine.cpp`**：实现程序化合成：

- **雨声**：白噪声 + 低通滤波（截止频率 ~2000Hz）+ 高通（~500Hz）。音量随 currentWeather == 1 切换。
- **风声**：粉噪声 + 低通滤波（截止频率 ~800Hz）+ 慢速振幅调制（LFO ~0.2Hz）。音量随 currentWeather == 2 切换。
- **雷声**：低频脉冲（80Hz 正弦波）+ 包络衰减（attack 5ms, decay 1.5s）+ 上层白噪声（模拟空气炸裂感）+ 多次延迟（模拟回声）。在 triggerThunder(delaySec) 中用定时器延迟触发。

**miniaudio API 使用**：
- 用 `ma_engine_init()` 初始化引擎
- 用 `ma_noise_init()` 创建噪声节点
- 用 `ma_lpf_init()` 创建低通滤波器节点
- 用 `ma_node_graph` 连接节点：noise -> filter -> output

#### 6.3 在 main.cpp 中集成

```cpp
#include "AudioEngine.h"
AudioEngine audio;
audio.setWeather(currentWeather);  // 初始

// 在渲染循环中检测天气切换：
static int lastWeather = -1;
if (currentWeather != lastWeather) {
    audio.setWeather(currentWeather);
    lastWeather = currentWeather;
}

// 雷电触发时（5.1 中已包含）：
audio.triggerThunder(delaySec);
```

#### 6.4 ImGui 音量控件

在 ImGui 面板中加：
```cpp
float volume = 0.5f;
ImGui::SliderFloat("Volume", &volume, 0.0f, 1.0f);
audio.setVolume(volume);
```

---

### 阶段 7：ImGui 面板整合 + 清理

#### 7.1 完整 ImGui 面板内容

整合所有新功能的控件：
- FPS 显示
- Time of day 滑块 + Pause 复选框 + Time Speed 滑块
- Weather 下拉框（Sunny/Rain/Snow）
- Bloom 开关 + Strength + Threshold
- Cloud Density 滑块（新）
- Snow Accumulation 显示+手动重置（可选）
- Shadow 开关（新，可选）
- Volume 滑块（新）

#### 7.2 更新 .trae/rules/ai-context.md

- 第 1 节功能矩阵：加入阴影/水面/云层/雷电/声音
- 第 3.1 节渲染流程：加入 shadow pass 和 water pass
- 第 3.3 节 uniform 列表：更新所有着色器的 uniform
- 第 4 节关键参数：加入 SHADOW_WIDTH、blurWeights、lightningInterval 等
- 第 6 节构建：加入 miniaudio 依赖
- 第 7.5 节已知限制：移除"无阴影/水面/云层"等条目
- 第 9 节变更历史：加入本次变更

---

## 四、文件清单

### 新建文件
1. `shaders/shadow_depth.vs` - 阴影深度 pass 顶点着色器
2. `shaders/shadow_depth.fs` - 阴影深度 pass 片元着色器
3. `shaders/water.vs` - 水面顶点着色器
4. `shaders/water.fs` - 水面片元着色器
5. `src/AudioEngine.h` - 音频引擎声明
6. `src/AudioEngine.cpp` - 音频引擎实现（程序化合成）

### 修改文件
1. `CMakeLists.txt` - 加入 miniaudio FetchContent，把 AudioEngine.cpp 加入源文件列表
2. `src/main.cpp` - 大量修改：启用 Bloom、启用 ImGui、阴影 pass、水面 pass、雷电状态、雪积累、音频集成
3. `shaders/object.vs` - 添加 lightSpaceMatrix uniform 和 FragPosLightSpace 输出
4. `shaders/object.fs` - 添加阴影计算、雪积累、weatherType uniform
5. `shaders/decoration.vs` - 添加 lightSpaceMatrix uniform 和 FragPosLightSpace 输出
6. `shaders/decoration.fs` - 添加阴影计算
7. `shaders/skybox.fs` - 添加 noise() 函数和云层计算
8. `shaders/final_composite.fs` - 添加 lightningIntensity uniform
9. `src/ParticleSystem.h` - 扩展 Particle 类型支持 splash
10. `src/ParticleSystem.cpp` - 实现溅射粒子
11. `.trae/rules/ai-context.md` - 更新文档

---

## 五、假设与决策

### 决策
1. **TIME_SPEED 改为非 const**：以便 ImGui 滑块调整。
2. **shadow_depth.vs 用 isTerrain uniform 区分地形/装饰物**：避免维护两个着色器。
3. **水面采用简化方案**：只反射天空颜色 + 程序化波纹，不渲染反射 pass，性能优先。
4. **溅射粒子池**：预分配 500 个 slot（在 5000 主粒子之外再加 500），从尾部查找 life<=0 的复用。
5. **miniaudio 用 FetchContent 集成**：与项目现有依赖管理方式一致。
6. **声音用节点图（ma_node_graph）合成**：miniaudio 原生支持，比波形文件更灵活。

### 假设
1. 用户机器已安装 MinGW-w64 + CMake + Git，且能联网（FetchContent 拉取 miniaudio）。
2. 用户接受性能下降：阴影 pass + 水面 + 程序化云层 + 音频会增加 CPU/GPU 负担。在 1280×720 + 5000 粒子下，预计从 ~60fps 降到 ~30-45fps（仍可接受）。
3. miniaudio 在 Windows 上的 WASAPI 后端无需额外配置。
4. 用户希望保持现有视觉风格（卡通/低多边形），不追求 photorealistic。

---

## 六、验证步骤

每阶段完成后用以下方式验证：

### 阶段 1 验证
- 编译通过：`cmake --build build -j`
- 运行 `.\build\weather_system.exe`
- 看到 ImGui 面板显示在左上角，含 FPS/Time/Weather/Bloom 控件
- 调整 Bloom Strength 滑块，看到太阳/月亮有明显光晕变化
- 调整 Bloom Threshold，看到光晕范围变化

### 阶段 2 验证
- 树木和岩石在地形上投下阴影
- 阴影方向与太阳方向一致
- 时间流逝时阴影方向旋转
- 没有严重的 shadow acne 或 peter panning

### 阶段 3 验证
- 天空中有飘动的云层
- 云层在白天/黄昏/夜晚颜色不同
- 云层密度可通过 ImGui 调整

### 阶段 4 验证
- 场景中有一个湖面
- 水面反射天空颜色
- 水面有波纹动画
- 视角越平，反射越强（菲涅尔）

### 阶段 5 验证
- 雨天随机出现全屏白光（雷电），随后听到雷声（阶段 6 完成后）
- 雨滴落地有小溅射粒子
- 雪天持续一段时间后，地形高处变白
- 切换回晴天，雪逐渐融化

### 阶段 6 验证
- 切换到雨天，听到雨声
- 切换到雪天，听到风声
- 雷电触发后 0.5-2 秒听到雷声
- ImGui Volume 滑块可调音量

### 阶段 7 验证
- 编译通过，无警告
- ai-context.md 更新完整
- 所有 ImGui 控件响应正确

---

## 七、实施顺序建议

按以下顺序实施，每完成一步可单独编译：

1. **阶段 1**（Bloom + ImGui）→ 编译验证
2. **阶段 3**（云层，简单，修改一个文件）→ 编译验证
3. **阶段 2**（阴影映射，最复杂，新建两个着色器 + 修改多个）→ 编译验证
4. **阶段 4**（水面，新建着色器 + 几何体）→ 编译验证
5. **阶段 5**（雷电 + 雨雪细节，分散修改多个文件）→ 编译验证
6. **阶段 6**（音频，新建 AudioEngine + CMake 修改）→ 编译验证
7. **阶段 7**（ImGui 整合 + 文档更新）→ 最终验证

---

## 八、风险与回退

### 风险
1. **miniaudio 编译/链接问题**：miniaudio 在 Windows 上需要链接 `ole32`、`winmm` 等。CMakeLists.txt 中可能需要 `target_link_libraries(weather_system PRIVATE ole32 winmm)`。
2. **shadow acne**：可能需要调整 bias。
3. **性能**：如果降到 <30fps，可降低 shadow map 分辨率到 512，或减少粒子数到 3000。
4. **miniaudio 雷声合成可能效果不佳**：备用方案是用正弦波 + 噪声简单叠加，效果接近低频鼓声。

### 回退
- 如果某个阶段导致编译失败，可以 git stash 该阶段修改，继续其他阶段。
- 关键功能（Bloom + ImGui）应优先完成，作为最小可交付。
