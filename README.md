# 动态天气与昼夜交替系统

一个基于 **OpenGL 3.3 Core Profile** 的实时渲染演示程序，使用 C++17 编写。本项目的核心目标是展示多种计算机图形学技术：程序化天空盒、冯氏光照、地形噪声生成、粒子天气效果、Bloom 后处理、程序化音效以及阴影映射。

![项目截图](screenshot.png)

> 本项目为大学计算机图形学课程大作业。

---

## 技术栈

| 类别 | 技术 |
|------|------|
| 语言 | C++17 |
| 图形 API | OpenGL 3.3 Core Profile |
| 构建系统 | CMake 3.14+ |
| 窗口管理 | GLFW 3.4 |
| 扩展加载 | GLAD v0.1.36 |
| 数学库 | GLM 1.0.1 |
| GUI 调试面板 | Dear ImGui v1.90.9 |
| 音频引擎 | miniaudio (自动拉取) |
| 模型加载 | tinyobjloader + tinygltf + stb_image (自动拉取) |
| 编译器 | MinGW-w64 g++ 16.1.0 (MSYS2 UCRT64) |

---

## 功能特性

- **昼夜交替系统**：基于时间自动计算太阳方向、光照颜色和天空渐变色。
- **程序化天空盒**：动态渐变背景、星空哈希噪声、太阳/月亮圆盘渲染、程序化云层。
- **FBM 地形渲染**：60×60 网格地形，顶点着色器中基于 FBM 噪声进行高度位移，片元着色器中生成程序化草地纹理。
- **冯氏光照模型**：平行光环境光 + 漫反射 + 镜面反射。
- **阴影映射**：1024×1024 深度贴图，PCF 3×3 柔化阴影，含阴影痤疮偏移。
- **雾效**：指数雾，雾颜色与天空底部颜色保持一致，雨天自动增浓并变冷色调。
- **天气粒子系统**：5000 个粒子，支持晴天、雨天、雪天三种天气状态；雨滴落地产生飞溅效果。
- **积雪累积**：下雪时地形积雪逐渐增厚，切换天气后缓慢融化。
- **闪电特效**：雨天随机触发闪电闪白，并伴有延迟雷声。
- **水面渲染**：程序化波浪扰动法线，基于天空渐变反射 + 菲涅耳效应。
- **场景装饰物**：外部加载的 Kenney 卡通模型（20 棵树、30 块岩石、5 座小木屋），支持 OBJ(MTL) 和 GLB 格式。
- **Bloom 后处理**：HDR 渲染、亮度提取、高斯模糊、合成与 Reinhard 色调映射。
- **程序化音效**：基于 miniaudio 实时合成雨声（白噪声 + 低通滤波）、风声（粉红噪声 + 低频振荡调制）和雷声（80Hz 正弦 + 滤波噪声 + 指数衰减包络）。
- **ImGui 调试面板**：实时调整时间、天气、Bloom 参数、音量并显示 FPS。

---

## 项目结构

```
weather/
├── CMakeLists.txt
├── README.md
├── models/                              # 外部加载的卡通模型
│   ├── tree.obj / tree.mtl              # 树木（Kenney Nature Kit）
│   ├── rock.obj / rock.mtl              # 岩石（Kenney Nature Kit）
│   ├── gltf/cabin/cabin.glb             # 小木屋（Kenney City Kit Suburban）
│   └── kenney_*/                        # Kenney 资源包原始文件（含许可）
├── shaders/
│   ├── object.vs / object.fs            # 地形着色器（FBM 位移 + 程序化草地 + 积雪）
│   ├── skybox.vs / skybox.fs            # 天空盒着色器（渐变 + 星空 + 日月 + 云层）
│   ├── particle.vs / particle.fs        # 粒子着色器（雨/雪/飞溅）
│   ├── decoration.vs / decoration.fs    # 装饰物着色器（Phong 光照 + 阴影 + 法线贴图）
│   ├── water.vs / water.fs              # 水面着色器（程序化波浪 + 反射 + 菲涅耳）
│   ├── shadow_depth.vs / shadow_depth.fs# 阴影深度着色器
│   ├── postprocess.vs                   # 后处理通用顶点着色器
│   ├── brightness_extract.fs            # Bloom：亮度提取
│   ├── blur.fs                          # Bloom：高斯模糊
│   └── final_composite.fs               # Bloom：最终合成（含闪电闪白）
└── src/
    ├── main.cpp                         # 程序入口与主渲染循环
    ├── Shader.h                         # 着色器编译/链接/Uniform 工具类
    ├── Camera.h                         # FPS 摄像机
    ├── AudioEngine.h / AudioEngine.cpp  # 程序化音频引擎（雨/风/雷声合成）
    ├── ModelLoader.h / ModelLoader.cpp  # 模型加载器（OBJ + GLTF/GLB 格式）
    ├── ParticleSystem.h / ParticleSystem.cpp # 粒子系统（CPU 管理 + GL_POINTS 渲染）
    └── Geometry.h                       # 程序化几何体生成（圆柱/圆锥体）
```

---

## 构建与运行

### 环境准备

1. 安装 [MSYS2](https://www.msys2.org/) 并更新包管理器。
2. 安装 MinGW-w64 UCRT64 工具链：

```bash
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-make
```

3. 将 UCRT64 的 `bin` 目录添加到系统 `PATH`：

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
```

### 编译运行

```powershell
cmake -B build -S . -G "MinGW Makefiles"
cmake --build build -j
.\build\weather_system.exe
```

依赖（GLFW、GLAD、GLM、ImGui、miniaudio、tinyobjloader、tinygltf、stb_image）会通过 CMake `FetchContent` 自动从 GitHub 拉取，无需手动安装。

> **注意**：外部模型文件（`models/` 目录下的 `.obj` / `.mtl` / `.glb`）需要手动下载。请参考 `models/kenney_*/` 目录下的许可文件获取原始资源包。

---

## 交互控制

| 按键 | 功能 |
|------|------|
| `W` / `A` / `S` / `D` | 移动摄像机 |
| 鼠标移动 | 旋转视角 |
| 鼠标滚轮 | 缩放 |
| `Esc` | 退出程序 |
| `1` | 切换为晴天 |
| `2` | 切换为雨天 |
| `3` | 切换为雪天 |
| `空格` | 暂停/恢复时间流逝 |
| `Tab` | 切换鼠标模式（FPS 相机 / ImGui 操作） |

---

## 渲染流程

每帧渲染按以下顺序执行：

### 0. 阴影通道
- 从光源视角将场景深度渲染到 1024×1024 阴影贴图（`shadowFBO`）
- 地形启用 `getHeight()` 位移，装饰物无位移
- 正面剔除（`GL_FRONT`）以减少阴影痤疮

### 1. 场景渲染到 HDR FBO
- 天空盒（`GL_LEQUAL`，禁用深度写入）
- 地形（程序化草地纹理 + 积雪累积）
- 水面（半透明，程序化波浪 + 天空反射 + 菲涅耳效应）
- 天气粒子（雨天/雪天时）
- 装饰物（外部加载的 Kenney 模型，含阴影和法线贴图）

### 2. Bloom 后处理
- 亮度提取 → pingpongFBO[0]
- Ping-Pong 水平/垂直高斯模糊（10 次迭代）
- 最终合成到默认帧缓冲（Reinhard 色调映射 + Gamma 校正 + 闪电闪白叠加）

### 3. ImGui 渲染
- 绘制调试面板到默认帧缓冲最上层

---

## 音频系统

音频引擎基于 **miniaudio** 实时合成程序化音效，无需外部音频文件：

| 音效 | 合成方式 |
|------|----------|
| **雨声** | 白噪声 → 单极低通滤波（~2000Hz），混合少量原始噪声增加质感 |
| **风声** | 粉红噪声（Paul Kellet 7 阶段算法）→ 单极低通滤波（~500Hz）→ LFO 幅度调制（0.2Hz） |
| **雷声** | 80Hz 正弦波 + 300Hz 低通滤波噪声，指数衰减包络（时间常数 ~1.5s） |

- 音量可在 ImGui 面板中调节（0~1）
- 雨天自动触发随机间隔的闪电及延迟雷声
- 天气切换时音频增益平滑过渡（指数逼近，时间常数 ~0.5s）

---

## 外部模型

程序使用以下外部模型（来源：Kenney Assets，CC0 许可）：

| 模型 | 格式 | 来源包 | 说明 |
|------|------|--------|------|
| `models/tree.obj` | OBJ + MTL | Kenney Nature Kit | 纯色材质，无贴图 |
| `models/rock.obj` | OBJ + MTL | Kenney Nature Kit | 纯色材质，无贴图 |
| `models/gltf/cabin/cabin.glb` | GLB | Kenney City Kit Suburban | 含漫反射贴图 + 法线贴图 |

OBJ 文件使用 tinyobjloader 加载，GLB 文件使用 tinygltf 加载（支持索引缓冲和多种索引格式）。

---

## 关键参数

| 参数 | 值 |
|------|-----|
| 窗口分辨率 | 1280 × 720 |
| 地形尺寸 | 50 × 50 |
| 地形网格细分 | 60 × 60 |
| 地形高度振幅 | 3.0 |
| 粒子数量 | 5000（主粒子）+ 500（飞溅粒子） |
| 树木数量 | 20 |
| 岩石数量 | 30 |
| 小木屋数量 | 5 |
| 雾密度 | 0.02（晴天/雪天），0.035（雨天） |
| 阴影贴图分辨率 | 1024 × 1024 |
| Bloom 默认强度 | 0.5 |
| Bloom 亮度阈值 | 0.8 |
| 模糊迭代次数 | 10 |
| 音频采样率 | 44100 Hz |

---

## 许可证

本项目为课程作业，仅供学习交流使用。外部模型来自 [Kenney Assets](https://kenney.nl/)（CC0 许可），详见 `models/kenney_*/License.txt`。
