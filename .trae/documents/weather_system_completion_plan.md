# 动态天气系统完善计划 - 剩余阶段

> 创建时间：2026-07-08
> 目标：完成原计划的阶段6（程序化声音）和阶段7（ImGui 整合 + 文档更新）
> 前置状态：阶段1-5 已完成并编译通过（`build\weather_system.exe` 已于 2026/7/8 2:15 生成）

---

## 一、当前状态分析

### 已完成（阶段 1-5，已编译验证）

| 阶段 | 功能 | 状态 | 关键证据 |
|------|------|------|---------|
| 1 | Bloom 后处理管线 + ImGui 面板 | ✅ | `main.cpp:848-885` 调用 brightness/blur/final shader + renderQuad；`main.cpp:888-916` NewFrame/Render |
| 2 | 阴影映射 | ✅ | shadowFBO + shadowMap + shadow pass + PCF 3x3 |
| 3 | 动态云层 | ✅ | `skybox.fs:118-145` FBM 云层 + cloudDensity uniform + ImGui 滑块 |
| 4 | 水面反射 | ✅ | water.vs/fs + waterVAO + 菲涅尔 + 程序化波纹 |
| 5 | 雷电 + 雨雪细节 | ✅ | lightningIntensity 衰减 + snowAccumulation + splash 粒子 + 雨雾增强 |

当前 ImGui 面板已包含：FPS、Time、Pause、TimeSpeed、Weather、Bloom（开关/强度/阈值）、Cloud Density。

### 未完成

- **阶段 6：程序化声音** — CMakeLists 无 miniaudio，无 AudioEngine 文件，main.cpp 无音频代码
- **阶段 7：ImGui 整合 + 文档更新** — 缺少 Volume 滑块；`.trae/rules/ai-context.md` 未反映新功能

---

## 二、用户确认的需求范围（沿用原计划）

| 模块 | 选择 |
|------|------|
| 声音 | 程序化合成（雨声 + 风声 + 雷声），用 miniaudio 库 |
| 推进方式 | 全部一次做完 |

---

## 三、实施计划

### 阶段 6：程序化声音（miniaudio）

#### 6.1 集成 miniaudio 到 CMakeLists.txt

**修改 `CMakeLists.txt`**：在 Dear ImGui 段之后、main executable 段之前添加 miniaudio FetchContent。

```cmake
# ---------- miniaudio ----------
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
)
FetchContent_MakeAvailable(miniaudio)
```

**修改 add_executable 源文件列表**：加入 `src/AudioEngine.cpp`。

**修改 target_include_directories**：加入 `${miniaudio_SOURCE_DIR}`。

**修改 target_link_libraries**：Windows 下加入 `ole32 winmm`（miniaudio WASAPI 后端需要）。

```cmake
if(WIN32)
    target_link_libraries(weather_system PRIVATE ole32 winmm)
endif()
```

#### 6.2 新建 AudioEngine 类

**技术决策**：采用**自定义数据源回调方案**。原因：
- miniaudio 节点图 API（ma_node_graph + ma_noise + ma_lpf）虽然官方推荐，但连接复杂、版本间 API 有变动
- 自定义 `ma_data_source` 回调可以在一个 PCM 缓冲区中混合所有声音（雨/风/雷），精确控制雷声包络
- 对大学作业而言，简单可靠优先于架构优雅

**`src/AudioEngine.h`**：
```cpp
#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <mutex>

struct ma_engine;
struct ma_device;
struct ma_noise;

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    bool init();                          // 初始化 ma_engine + 设备
    void shutdown();
    void setWeather(int weather);         // 0 sunny, 1 rain, 2 snow
    void triggerThunder(float delaySec);  // 雷电触发时调用（延迟播放雷声）
    void setVolume(float v);              // 0..1 主音量
    void update(float deltaTime);         // 每帧调用，处理雷声延迟触发和包络

private:
    void generateFrame(float* out, unsigned int frameCount);  // 生成一帧 PCM

    // miniaudio 设备回调
    static void dataCallback(ma_device* pDevice, void* pOutput,
                             const void* pInput, ma_uint32 frameCount);

    ma_engine* engine_ = nullptr;
    ma_device* device_ = nullptr;
    std::mutex mutex_;

    // 天气状态
    int currentWeather_ = 0;   // 0 sunny, 1 rain, 2 snow
    float volume_ = 0.5f;

    // 雨声参数
    float rainGain_ = 0.0f;    // 平滑过渡到目标音量

    // 风声参数
    float windGain_ = 0.0f;
    float windLfoPhase_ = 0.0f;

    // 雷声参数
    float thunderDelay_ = -1.0f;   // 倒计时，<=0 触发
    float thunderEnvelope_ = 0.0f; // 雷声包络
    float thunderPhase_ = 0.0f;    // 低频正弦相位

    // 噪声生成器状态（简单 LCG，避免依赖 miniaudio 内部 API）
    unsigned int lcgState_ = 12345;
    float whiteNoise();      // 返回 -1..1 白噪声
    float pinkNoiseState_[7]; // Paul Kellet 粉噪声滤波器状态
    float pinkNoise();
};

#endif
```

**`src/AudioEngine.cpp`**：实现程序化合成

核心算法（在 `generateFrame` 中）：
1. **雨声**：白噪声 → 低通滤波（一阶 IIR，截止 ~2000Hz）→ 音量 `rainGain_`（雨天时平滑升到 0.4，其他天气降到 0）
2. **风声**：粉噪声（Paul Kellet 算法）→ 低通滤波（截止 ~500Hz）→ 慢速 LFO 振幅调制（0.2Hz）→ 音量 `windGain_`（雪天时升到 0.3，其他降到 0）
3. **雷声**：触发后包络从 1.0 指数衰减（~1.5s）→ 低频正弦（80Hz）+ 白噪声叠加 → 通过 `thunderEnvelope_` 控制音量

**数据源回调**：使用 `ma_device`（直接输出到声卡），在回调中调用 `generateFrame` 填充输出缓冲区。配置：采样率 44100，双声道，float32。

**LCG 白噪声**：
```cpp
float AudioEngine::whiteNoise() {
    lcgState_ = lcgState_ * 1103515245u + 12345u;
    return (float)((lcgState_ >> 16) & 0xFFFF) / 32768.0f - 1.0f;
}
```

**Paul Kellet 粉噪声**（标准算法，7 阶）：
```cpp
float AudioEngine::pinkNoise() {
    float white = whiteNoise();
    pinkNoiseState_[0] = 0.99886f * pinkNoiseState_[0] + white * 0.0555179f;
    pinkNoiseState_[1] = 0.99332f * pinkNoiseState_[1] + white * 0.0750759f;
    // ... (共 7 个状态)
    float pink = pinkNoiseState_[0] + pinkNoiseState_[1] + /* ... */;
    return pink * 0.11f;
}
```

#### 6.3 在 main.cpp 中集成

**添加 include**：
```cpp
#include "AudioEngine.h"
```

**在 main() 中初始化**（在 ImGui 初始化之后、渲染循环之前）：
```cpp
// ----- Audio -----
AudioEngine audio;
if (!audio.init()) {
    std::cerr << "Warning: audio engine init failed, continuing without sound\n";
}
audio.setWeather(currentWeather);
```

**在渲染循环中**：
```cpp
// 天气切换检测
static int lastWeather = -1;
if (currentWeather != lastWeather) {
    audio.setWeather(currentWeather);
    lastWeather = currentWeather;
}

// 雷电触发时（在 lightningIntensity = 1.0f 之后）：
audio.triggerThunder(thunderDelayDist(lightningRng));

// 每帧更新音频
audio.update(deltaTime);
```

**在 cleanup 中**：
```cpp
audio.shutdown();
```

#### 6.4 ImGui Volume 控件

在 ImGui 面板中（Cloud Density 之后）添加：
```cpp
ImGui::Separator();
static float volume = 0.5f;
ImGui::SliderFloat("Volume", &volume, 0.0f, 1.0f);
audio.setVolume(volume);
```

---

### 阶段 7：ImGui 整合 + 文档更新

#### 7.1 ImGui 面板整合

当前面板已有：FPS、Time、Pause、TimeSpeed、Weather、Bloom、Cloud Density。
阶段 6 会添加 Volume。
额外添加（可选）：
- Snow Accumulation 进度条（只读显示当前值）

```cpp
ImGui::Separator();
ImGui::Text("Snow Accum: %.2f", snowAccumulation);
```

#### 7.2 更新 `.trae/rules/ai-context.md`

**第 1 节功能矩阵**：添加新行
- 阴影映射 | 深度 FBO + 正交投影 + PCF 3x3 软阴影 | `shadow_depth.vs/fs`, `object.fs`, `decoration.fs`
- 水面反射 | 程序化波纹 + 菲涅尔 + 天空颜色反射 | `water.vs/fs`
- 动态云层 | FBM 4 octaves + 昼夜颜色变化 | `skybox.fs`
- 雷电系统 | 随机触发 + 指数衰减 + 全屏白光 | `main.cpp`, `final_composite.fs`
- 雨雪细节 | 雪积累 + 雨滴溅射粒子 + 雨雾增强 | `object.fs`, `ParticleSystem.cpp`
- 程序化声音 | miniaudio 自定义数据源合成雨声/风声/雷声 | `AudioEngine.h/.cpp`

**第 1 节属性表**：添加
- 音频库 | miniaudio 0.11.21

**第 2 节项目结构**：添加新文件
- `src/AudioEngine.h` / `src/AudioEngine.cpp`
- `shaders/shadow_depth.vs` / `shaders/shadow_depth.fs`
- `shaders/water.vs` / `shaders/water.fs`

**第 3.1 节渲染流程**：更新为
```
0. 阴影 pass（渲染深度到 shadowFBO）
1. 场景渲染到 HDR FBO
   ├── 天空盒（含云层）
   ├── 地形（含雪积累）
   ├── 水面
   ├── 粒子（含溅射）
   └── 装饰物（含阴影）
2. Bloom 后处理（亮度提取 → 模糊 → 合成 + 雷电白光 + 色调映射）
3. ImGui 渲染
```

**第 3.3 节 uniform 列表**：更新所有着色器
- skybox: 添加 `cloudDensity`
- object: 添加 `lightSpaceMatrix`, `shadowMap`, `snowAccumulation`, `weatherType`
- decoration: 添加 `lightSpaceMatrix`, `shadowMap`
- final_composite: 添加 `lightningIntensity`
- water: 新增 `skyTopColor`, `skyBottomColor`, `fogColor`, `fogDensity`, `time`, `viewPos`
- shadow_depth: 新增 `model`, `lightSpaceMatrix`, `isTerrain`

**第 4 节关键参数**：添加
- 阴影分辨率 | 1024×1024 | `SHADOW_WIDTH/HEIGHT`
- 阴影正交范围 | -35..35 | `lightProjection`
- 模糊权重 | `{0.227, 0.195, 0.122, 0.054, 0.016}` | `blurWeights[5]`
- 雷电间隔 | 3-10 秒 | `lightningIntervalDist`
- 雷电衰减系数 | 4.0 | `exp(-deltaTime * 4.0f)`
- 雪积累速率 | +0.05/s（雪天）/ -0.1/s（其他）| `snowAccumulation`
- 雨雾密度 | 0.035 | `currentFogDensity`
- 音频采样率 | 44100 Hz | AudioEngine

**第 5 节交互控制**：添加
- ImGui Volume 滑块控制音量

**第 6 节构建与运行**：添加 miniaudio 依赖说明 + Windows 链接 ole32/winmm

**第 7.5 节已知限制**：移除"无阴影/水面/云层"相关条目；添加
- miniaudio 设备初始化失败时静默降级（无声音但程序可运行）

**第 9 节变更历史**：添加 2026-07-08 条目
- 完成阴影映射、水面反射、动态云层、雷电系统、雨雪细节、程序化声音

---

## 四、文件清单

### 新建文件
1. `src/AudioEngine.h` — 音频引擎声明
2. `src/AudioEngine.cpp` — 音频引擎实现（自定义数据源合成雨/风/雷）

### 修改文件
1. `CMakeLists.txt` — 添加 miniaudio FetchContent、AudioEngine.cpp 源文件、ole32/winmm 链接
2. `src/main.cpp` — 集成 AudioEngine（include、初始化、天气切换、雷电触发、update、shutdown、ImGui Volume）
3. `.trae/rules/ai-context.md` — 全面更新文档

---

## 五、假设与决策

### 决策
1. **miniaudio 用 FetchContent 集成**：与项目现有依赖管理方式一致（GLFW/GLM/GLAD/ImGui 都是 FetchContent）。
2. **音频合成采用自定义 ma_device 回调**：不使用节点图 API，避免版本兼容问题；在一个回调中混合所有声音，简单可靠。
3. **白噪声用 LCG**：不依赖 miniaudio 内部 ma_noise API，自包含可移植。
4. **粉噪声用 Paul Kellet 算法**：业界标准，7 阶滤波，效果好。
5. **雷声 = 低频正弦 + 白噪声 + 指数包络**：简单但有效，模拟低频鼓声 + 空气炸裂。
6. **音频初始化失败不阻塞程序**：降级为无声，打印警告。

### 假设
1. 用户机器能联网（FetchContent 拉取 miniaudio）。
2. miniaudio 0.11.21 在 Windows WASAPI 后端无需额外配置。
3. 用户接受轻微性能开销（音频回调在独立线程，不影响渲染）。

---

## 六、验证步骤

### 阶段 6 验证
1. `cmake --build build -j` 编译通过（miniaudio 拉取成功、AudioEngine 编译无误）
2. 运行 `.\build\weather_system.exe`
3. 切换到雨天（按 `2` 或 ImGui 下拉框）→ 听到雨声（持续白噪声 + 低通）
4. 雨天等待 3-10 秒 → 看到雷电白光 → 0.5-2 秒后听到雷声（低频轰鸣 + 衰减）
5. 切换到雪天（按 `3`）→ 听到风声（低频呼啸 + 慢速起伏）
6. 切换到晴天（按 `1`）→ 声音渐弱至静音
7. ImGui Volume 滑块调整 → 音量实时变化

### 阶段 7 验证
1. `cmake --build build -j` 编译通过，无警告
2. ImGui 面板显示所有控件：FPS/Time/Pause/TimeSpeed/Weather/Bloom/Cloud Density/Volume/Snow Accum
3. 所有控件响应正确
4. `.trae/rules/ai-context.md` 内容与代码一致（uniform 列表、文件清单、功能矩阵）

---

## 七、实施顺序

1. **阶段 6.1**：修改 CMakeLists.txt（miniaudio FetchContent + 链接库）
2. **阶段 6.2**：新建 AudioEngine.h / AudioEngine.cpp
3. **阶段 6.3**：修改 main.cpp 集成音频
4. **编译验证**：`cmake --build build -j`
5. **运行验证**：测试雨声/风声/雷声/音量
6. **阶段 7.1**：ImGui 面板整合（添加 Snow Accum 显示）
7. **阶段 7.2**：更新 ai-context.md
8. **最终编译验证**

---

## 八、风险与回退

### 风险
1. **miniaudio FetchContent 拉取失败**：网络问题。回退方案：手动下载 miniaudio.h 单文件到 `src/` 目录，直接 include。
2. **miniaudio 设备初始化失败**：某些声卡驱动问题。回退方案：`init()` 返回 false，main.cpp 检测后跳过音频，程序继续运行。
3. **音频回调产生爆音**：参数不当。预防：所有增益平滑过渡（一阶低通），避免阶跃。
4. **编译警告**：miniaudio 可能产生未使用变量警告。预防：不改 miniaudio 源码，必要时用 `#pragma` 抑制。

### 回退
- 如果阶段 6 导致编译失败且无法快速修复，可暂时注释掉 `#include "AudioEngine.h"` 和相关调用，先完成阶段 7 文档更新（文档中标注音频为"待实现"）。
