# AI 上下文文档 — 动态天气与昼夜交替系统

> 创建时间：2026-07-06
> 用途：帮助 AI 助手快速理解项目架构、约束、和修改约定，确保后续迭代保持代码质量和风格一致。

---

## 1. 项目概览

| 属性 | 值 |
|------|-----|
| 项目名称 | 动态天气与昼夜交替系统 (Dynamic Weather & Day-Night Cycle) |
| 类型 | 大学计算机图形学课程大作业 |
| 语言 | C++17 |
| 图形 API | OpenGL 3.3 Core Profile |
| 构建系统 | CMake 3.14+ (FetchContent 管理依赖) |
| 窗口库 | GLFW 3.4 |
| 扩展加载 | GLAD v0.1.36 |
| 数学库 | GLM 1.0.1 |
| GUI 调试面板 | Dear ImGui v1.90.9 |
| 音频库 | miniaudio 0.11.21 |
| 模型加载 | tinyobjloader v2.0.0rc9 + tinygltf v2.9.3 |
| 编译器 | MinGW-w64 (g++ 16.1.0, MSYS2 UCRT64) |

### 核心功能矩阵

| 功能 | 实现方式 | 关键文件 |
|------|---------|---------|
| 昼夜交替 | CPU 计算 sunDir/lightColor/skyGradient → shader uniform | `main.cpp:computeSkyState()`, `skybox.fs` |
| 动态天空盒 | 程序化渐变 + 星空哈希 + 太阳/月亮圆盘 + FBM 云层 | `skybox.vs/fs` |
| 地形渲染 | 60×60 网格，顶点着色器 FBM 高度位移 + 片元着色器程序化草地纹理 + 雪积累 | `object.vs/fs` |
| 冯氏光照 | 平行光 → 环境光 + 漫反射 + 镜面反射 | `object.fs`, `decoration.fs` |
| 雾效 | 指数雾，雾颜色 = 天空底部色（雨天冷色调增强） | `object.fs`, `decoration.fs`, `water.fs` |
| 天气粒子系统 | CPU 端 5000+500 粒子，GL_POINTS 渲染，雨/雪/溅射三种类型 | `ParticleSystem.h/.cpp`, `particle.vs/fs` |
| 场景装饰物 | Kenney Assets 卡通低多边形模型：树/岩石为 Nature Kit OBJ（MTL 纯色），小木屋为 City Kit Suburban GLB（纹理贴图）；共 20 树 + 30 岩石 + 5 木屋 | `ModelLoader.h/.cpp`, `models/*.obj/*.mtl`, `models/gltf/cabin/*`, `decoration.vs/fs` |
| Bloom 后处理 | HDR FBO → 亮度提取 → Ping-Pong 高斯模糊 → 叠加合成 → Reinhard 色调映射 + Gamma 校正 | `brightness_extract.fs`, `blur.fs`, `final_composite.fs` |
| 阴影映射 | 深度 FBO + 正交投影 + PCF 3x3 软阴影 | `shadow_depth.vs/fs`, `object.fs`, `decoration.fs` |
| 水面反射 | 程序化波纹 + 菲涅尔效应 + 天空颜色反射 | `water.vs/fs` |
| 雷电系统 | 随机触发（3-10s 间隔）+ 指数衰减 + 全屏白光叠加 | `main.cpp`, `final_composite.fs` |
| 雨雪细节 | 雪积累（高处变白）+ 雨滴溅射粒子 + 雨雾增强 | `object.fs`, `ParticleSystem.cpp` |
| 程序化声音 | miniaudio 自定义设备回调合成雨声（白噪声+低通）/风声（粉噪声+LFO）/雷声（低频正弦+噪声+包络） | `AudioEngine.h/.cpp` |
| ImGui 调试面板 | 时间/天气/Bloom/云密度/音量 滑块 + FPS/雪积累 显示 | `main.cpp` 渲染循环 |

---

## 2. 项目结构

```
weather/
├── CMakeLists.txt                  # FetchContent: GLFW, GLM, GLAD, ImGui, miniaudio, tinyobjloader
├── .gitignore
├── src/
│   ├── main.cpp                    # 程序入口，所有渲染逻辑 + 音频集成 + 模型加载
│   ├── Shader.h                    # Shader 工具类（编译/链接/Uniform）
│   ├── Camera.h                    # FPS 摄像机
│   ├── ParticleSystem.h            # 粒子系统声明（rain/snow/splash 三种类型）
│   ├── ParticleSystem.cpp          # 粒子系统实现
│   ├── AudioEngine.h               # 程序化音频引擎声明
│   ├── AudioEngine.cpp             # 程序化音频引擎实现（雨声/风声/雷声合成）
│   ├── ModelLoader.h               # OBJ/GLTF/GLB 模型加载声明（Mesh/Model 结构）
│   ├── ModelLoader.cpp             # tinyobjloader + tinygltf 集成 + 按材质分组 Mesh + 纹理加载 + draw/drawShadow/cleanup
│   └── Geometry.h                  # 程序化几何体生成（圆柱/圆锥/icosphere，已弃用，保留备用）
├── models/
│   ├── tree.obj / tree.mtl         # 树模型（Kenney Nature Kit tree_pineDefaultA，MTL 纯色）
│   ├── rock.obj / rock.mtl         # 岩石模型（Kenney Nature Kit rock_largeA，MTL 纯色）
│   ├── cabin.obj / cabin.mtl       # 旧手写小木屋模型（已弃用，保留备用）
│   └── gltf/
│       └── cabin/
│           ├── cabin.glb           # 小木屋模型（Kenney City Kit Suburban building-type-a）
│           └── Textures/
│               └── colormap.png    # 小木屋纹理图集
└── shaders/
    ├── object.vs / object.fs       # 地形着色器（高度噪声 + 草地纹理 + 雾 + 阴影 + 雪积累）
    ├── skybox.vs / skybox.fs       # 天空盒（渐变 + 星空 + 太阳/月亮 + FBM 云层）
    ├── particle.vs / particle.fs   # 粒子着色器（雨/雪/溅射点精灵）
    ├── decoration.vs / decoration.fs  # 装饰物着色器（冯氏光照 + 雾 + 阴影，objectColor 由 MTL Kd 驱动）
    ├── water.vs / water.fs         # 水面着色器（波纹 + 菲涅尔 + 天空反射）
    ├── shadow_depth.vs / shadow_depth.fs  # 阴影深度 pass（isTerrain uniform 区分地形/装饰物）
    ├── postprocess.vs              # 后处理通用顶点着色器
    ├── brightness_extract.fs       # 亮度提取
    ├── blur.fs                     # 高斯模糊
    └── final_composite.fs          # 最终合成（Bloom + 雷电白光 + 色调映射 + Gamma）
```

---

## 3. 架构约定

### 3.1 渲染流程（帧内顺序，不可改变）

```
0. 阴影 pass（渲染深度到 shadowFBO 1024×1024）
   ├── 地形（isTerrain=true，应用 getHeight 位移）
   └── 装饰物（isTerrain=false，树干/树冠/岩石）
1. 场景渲染到 HDR FBO (framebuffer, RGBA16F)
   ├── 天空盒（GL_LEQUAL, z=w，含 FBM 云层）
   ├── 地形（GL_LESS，含雪积累混合）
   ├── 水面（菲涅尔 + 程序化波纹 + 天空颜色反射）
   ├── 粒子（如果 currentWeather != 0，含溅射粒子）
   └── 装饰物（树干 → 树冠 → 岩石，含阴影计算）
2. Bloom 后处理
   ├── 亮度提取 → pingpongFBO[0]
   ├── Ping-Pong 水平/垂直模糊 10 次迭代
   └── 最终合成到默认帧缓冲（含雷电白光叠加 + Reinhard 色调映射 + Gamma）
3. ImGui 渲染到默认帧缓冲（最上层）
```

**关键约束**：ImGui 的 `NewFrame()` 必须在后处理之后、`Render()` 之前调用，因为 ImGui 需要读取当前帧缓冲。阴影 pass 必须在场景渲染之前完成，shadowMap 绑定到 texture unit 3。

### 3.2 顶点格式（统一为 8 floats）

所有几何体使用统一的顶点格式：`[pos(3) + normal(3) + texcoord(2)] = 8 floats`。

- 地形：`generateTerrain()` 生成，grid 50×50，60×60 细分
- 天空盒：`[pos(3)]`，3 floats stride，仅位置（在片元着色器中作为 viewDir 使用）
- 装饰物（树干/树冠/岩石）：`[pos(3) + normal(3) + texcoord(2)] = 8 floats`
- 粒子：`[pos(3) + color(4) + type(1)] = 8 floats`，`GL_DYNAMIC_DRAW`
- 全屏四边形：`[pos(2) + texcoord(2)] = 4 floats`（后处理专用）

### 3.2.1 全局 OpenGL 状态

```cpp
glEnable(GL_DEPTH_TEST);           // 深度测试
glEnable(GL_BLEND);                // 半透明混合（粒子需要）
glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
glEnable(GL_PROGRAM_POINT_SIZE);   // 允许顶点着色器设置 gl_PointSize（粒子系统需要）
```

### 3.3 着色器 Uniform 命名约定

| 着色器 | Uniform 列表 |
|--------|-------------|
| skybox | `view`, `projection`, `topColor`, `bottomColor`, `timeOfDay`, `cloudDensity` |
| object | `model`, `view`, `projection`, `viewPos`, `lightDir`, `lightColor`, `fogColor`, `fogDensity`, `lightSpaceMatrix`, `shadowMap`, `snowAccumulation`, `weatherType`（颜色由程序化纹理生成，无 objectColor） |
| decoration | `model`, `view`, `projection`, `viewPos`, `lightDir`, `lightColor`, `objectColor`（由 MTL Kd 驱动，Model::draw 逐 mesh 设置）, `fogColor`, `fogDensity`, `lightSpaceMatrix`, `shadowMap` |
| water | `model`, `view`, `projection`, `viewPos`, `skyTopColor`, `skyBottomColor`, `fogColor`, `fogDensity`, `time` |
| particle | `view`, `projection` |
| shadow_depth | `model`, `lightSpaceMatrix`, `isTerrain` |
| brightness_extract | `sceneTexture`, `brightnessThreshold` |
| blur | `image`, `horizontal`, `weight[5]` |
| final_composite | `sceneTexture`, `bloomTexture`, `exposure`, `bloomStrength`, `lightningIntensity` |

### 3.4 夜晚最低环境光约定

所有包含冯氏光照的片元着色器必须使用 `max(ambient, vec3(0.03))` 确保深夜场景微弱可见：

- `object.fs`：`max(ambientStrength * lightColor, vec3(0.03))`
- `decoration.fs`：`max(ambientStrength * lightColor, vec3(0.03))`

### 3.5 随机数生成约定

- 粒子系统：`ParticleSystem::rng`（`std::mt19937`，`random_device` 播种）
- 装饰物位置：`main.cpp` 中的 `std::mt19937 rng(42)`（固定种子，保证可复现布局）
- **禁止使用 `std::rand()` 或 `rng() % N`**

---

## 4. 关键参数速查

| 参数 | 位置 | 值 | 说明 |
|------|------|-----|------|
| 窗口分辨率 | `main.cpp` | 1280×720 | `SCR_WIDTH` / `SCR_HEIGHT` |
| 地形尺寸 | `main.cpp` | 50×50 | `generateTerrain(terrainVerts, 50.0f, 60)` |
| 地形高度振幅 | `object.vs` | fbm × 3.0 | `getHeight()` → `fbm(pos * 0.1) * 3.0` |
| 相机最低高度 | `Camera.h` | 3.5f | 避免穿透地形山丘 |
| 时间速度 | `main.cpp` | 0.3 rad/s | `TIME_SPEED`（可通过 ImGui 调整） |
| 粒子数量 | `main.cpp` | 5000+500 | 主粒子 5000 + 溅射粒子 500（`SPLASH_COUNT`） |
| 树木数量 | `main.cpp` | 20 | 随机分布在 [-20, 20]²，Kenney Nature Kit OBJ |
| 岩石数量 | `main.cpp` | 30 | 随机分布在 [-20, 20]²，Kenney Nature Kit OBJ |
| 小木屋数量 | `main.cpp` | 5 | 分布在 [7,20]×[-18,18]（避开水面），Kenney City Kit Suburban GLB |
| 雾密度 | `main.cpp` 渲染循环 | 0.02 / 0.035 | 晴天/雪天 0.02，雨天 0.035（`currentFogDensity`） |
| Bloom 默认强度 | `main.cpp` | 0.5 | `bloomStrength` |
| Bloom 亮度阈值 | `main.cpp` | 0.8 | `brightnessThreshold` |
| 模糊迭代次数 | `main.cpp` | 10 | `blurAmount` |
| 模糊权重 | `main.cpp` | `{0.227, 0.195, 0.122, 0.054, 0.016}` | `blurWeights[5]`（循环外一次性设置） |
| 阴影分辨率 | `main.cpp` | 1024×1024 | `SHADOW_WIDTH` / `SHADOW_HEIGHT` |
| 阴影正交范围 | `main.cpp` | -35..35 | `lightProjection` ortho |
| 雷电间隔 | `main.cpp` | 3-10 秒 | `lightningIntervalDist(3.0f, 10.0f)` |
| 雷电衰减系数 | `main.cpp` | 4.0 | `exp(-deltaTime * 4.0f)` |
| 雷声延迟 | `main.cpp` | 0.5-2 秒 | `thunderDelayDist(0.5f, 2.0f)`（光速快于声速） |
| 雪积累速率 | `main.cpp` | +0.05/s（雪天）/ -0.1/s（其他） | `snowAccumulation`（20s 满积累，10s 融化） |
| 音频采样率 | `AudioEngine.cpp` | 44100 Hz | 双声道 float32 |
| 音频雨声增益 | `AudioEngine.cpp` | 0.40 | 雨天目标增益 |
| 音频风声增益 | `AudioEngine.cpp` | 0.30 | 雪天目标增益 |

---

## 5. 交互控制速查

| 按键 | 功能 |
|------|------|
| `WASD` | 移动摄像机 |
| 鼠标 | 旋转视角 |
| 滚轮 | 缩放 |
| `ESC` | 退出 |
| `1` | 晴天 |
| `2` | 雨天 |
| `3` | 雪天 |
| `空格` | 暂停/恢复时间流逝 |
| `TAB` | 切换鼠标模式（FPS 相机 ↔ ImGui 操作） |

ImGui 面板额外提供：`timeOfDay` 滑块、时间暂停/速度、天气下拉框、Bloom 启用/强度/阈值、云密度、雪积累显示、音量滑块、FPS 显示。

---

## 6. 构建与运行

```powershell
# 设置 MinGW 工具链路径（MSYS2 UCRT64）
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH

# 首次构建
cmake -B build -S . -G "MinGW Makefiles"
cmake --build build -j

# 运行
.\build\weather_system.exe
```

依赖全部通过 CMake FetchContent 自动从 GitHub 拉取，无需手动安装：
- GLFW 3.4, GLM 1.0.1, GLAD v0.1.36, Dear ImGui v1.90.9, miniaudio 0.11.21, tinyobjloader v2.0.0rc9, tinygltf v2.9.3

Windows 下 miniaudio 需要链接 `ole32` 和 `winmm`（已在 CMakeLists.txt 中配置）。

---

## 7. 修改指南

### 7.1 添加新 uniform 时

1. 确保着色器中声明了该 uniform
2. 在 `main.cpp` 对应 `shader.use()` 之后、`glDrawArrays()` 之前调用 `setXxx()`
3. 检查 `Shader.h` 中是否有对应的 setter 方法（`setFloat`, `setVec3`, `setMat4` 等）

### 7.2 添加新几何体时

1. 使用 8-float 顶点格式：`[pos, normal, texcoord]`
2. 在 `Geometry.h` 中添加生成函数，或直接在 `main.cpp` 中生成
3. 创建 VAO + VBO，配置 `location=0(pos), 1(normal), 2(texcoord)`
4. 使用现有 `decorationShader`（支持冯氏光照 + 雾效）
5. 在 cleanup 代码中释放 VAO/VBO

### 7.3 修改着色器时

- 地形 `object.vs` 中的 `hash()/noise()/fbm()` 函数与 `object.fs` 中的同名函数**各自独立**，修改一边不影响另一边
- `skybox.fs` 中的 `hash()` 与地形着色器中的**各自独立**
- 修改后必须重新编译运行验证

### 7.4 后处理修改

- 模糊着色器的 `weight[5]` 数组在 `main.cpp` 中设置（循环外一次性设置），修改权重只需改此处
- 色调映射在 `final_composite.fs` 中，当前实现为 Reinhard；若需 ACES 色调映射需自行添加实现
- 添加新的后处理 pass 需创建新的 FBO + 纹理，并注意 active texture 单元的切换

### 7.5 已知限制

- 窗口大小改变时，FBO 纹理和 Bloom ping-pong 纹理不会重新分配（固定 1280×720）
- 粒子系统使用 `std::mt19937`，构造函数中 `random_device` 播种，每次运行粒子分布不同
- 装饰物使用固定种子 `rng(42)`，布局可复现
- 天空盒的星空在天顶附近投影变形较大（`viewDir.xz / (viewDir.y + 0.001)` 在 y→0 时发散）
- 阴影正交范围固定（-35..35），相机远离原点时阴影可能超出范围消失
- 水面采用简化方案，只反射天空颜色，不反射地形/装饰物
- miniaudio 设备初始化失败时静默降级（无声音但程序可运行）
- 音频回调在独立线程，通过 mutex 与主线程同步状态

---

## 8. 代码风格约定

- 中文注释用于业务逻辑说明，英文注释用于技术细节
- 着色器注释使用英文，保持行业惯例
- `main.cpp` 中 setup 代码使用 `// ----- Section -----` 分隔
- 全局变量在文件顶部声明，使用 `static` 限定文件作用域
- 类使用 `PascalCase`，函数使用 `camelCase`，变量使用 `camelCase`
- 着色器 uniform 使用 `camelCase`，`in`/`out` 变量使用 `PascalCase`

---

## 9. 变更历史

| 日期 | 变更内容 |
|------|---------|
| 2026-07-06 | 初始创建：基础框架、昼夜、粒子、ImGui |
| 2026-07-06 | 一轮视觉优化：星空、太阳/月亮、FBM 地形、草地纹理、雾效、树木岩石 |
| 2026-07-06 | 二轮后处理优化：HDR FBO、Bloom、色调映射、Gamma 校正 |
| 2026-07-06 | 修复：装饰物着色器与 main.cpp 接口错配、资源泄漏、随机数质量、死代码 |
| 2026-07-06 | 最终审查：树干/树冠分离着色、装饰物夜间可见性、AI 上下文文档 |
| 2026-07-06 | 文档校正：修复天空盒顶点描述、object uniform 列表、后处理修改指南；添加 GL_PROGRAM_POINT_SIZE；移除 object.fs 未使用 uniform |
| 2026-07-08 | 启用 Bloom 后处理管线 + ImGui 调试面板（修复半成品） |
| 2026-07-08 | 阴影映射：shadow_depth.vs/fs + PCF 3x3 软阴影 + object/decoration 阴影计算 |
| 2026-07-08 | 动态云层：skybox.fs FBM 4 octaves + 昼夜颜色变化 + cloudDensity uniform |
| 2026-07-08 | 水面反射：water.vs/fs + 菲涅尔 + 程序化波纹 + 天空颜色反射 |
| 2026-07-08 | 雷电系统：随机触发 + 指数衰减 + final_composite.fs 白光叠加 |
| 2026-07-08 | 雨雪细节：雪积累（object.fs）+ 雨滴溅射粒子（ParticleSystem 扩展 splash 类型）+ 雨雾增强 |
| 2026-07-08 | 程序化声音：miniaudio 集成 + AudioEngine 自定义设备回调合成雨声/风声/雷声 |
| 2026-07-08 | ImGui 整合：添加云密度/音量滑块 + 雪积累显示 |
| 2026-07-08 | 外部 OBJ 模型集成：tinyobjloader + ModelLoader 类 + tree/rock/cabin 三组 OBJ/MTL 模型，替换程序化几何体，新增 5 个小木屋 |
| 2026-07-08 | 卡通风格模型切换：树/岩石改用 Kenney Nature Kit OBJ（MTL 纯色），小木屋改用 Kenney City Kit Suburban GLB（纹理贴图）；新增 tinygltf 支持、decoration.fs 纹理/法线贴图支持、stb_image 实现冲突处理 |