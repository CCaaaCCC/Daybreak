# 动态天气与昼夜交替系统 - OpenGL 期末大作业实施方案

## 一、概述 (Summary)

本项目为大学计算机图形学期末大作业，主题为「动态天气与昼夜交替系统」。基于 Modern OpenGL (3.3+ Core Profile) 实现，使用 C++17，包含三大核心功能：
1. 基础场景架构（窗口、摄像机、Shader 工具类）
2. 动态天空盒与昼夜交替光照系统
3. 天气粒子系统（雨/雪）与 ImGui 交互调试面板

依赖管理统一使用 **CMake FetchContent**（从 GitHub 自动拉取 GLFW、GLM、GLAD、Dear ImGui 源码），导师/同学拉取代码后即可一键构建。

## 二、当前状态分析 (Current State Analysis)

- **项目目录**：`d:\Project\weather` 当前为空目录，需从零搭建。
- **开发环境**：Windows 操作系统，用户本地时区 `Etc/GMT-8`。
- **构建工具要求**：本机需预装 CMake (≥3.14 支持 FetchContent) 和一个 C++17 编译器（MSVC / MinGW / Clang 均可）。
- **关键技术决策（已与用户确认）**：
  - 依赖管理：CMake FetchContent 自动下载（无需 vcpkg、无需手动下载预编译库）。
  - ImGui：完整集成（滑块调节 timeOfDay、天气切换下拉框、FPS 显示）。

## 三、项目结构 (Project Structure)

```
d:\Project\weather\
├── CMakeLists.txt              # 主构建脚本（含 FetchContent 依赖管理）
├── .gitignore
├── src/
│   ├── main.cpp                # 程序入口、渲染循环、事件绑定
│   ├── Shader.h                # Shader 工具类（编译/链接/Uniform 设置）
│   ├── Camera.h                # FPS 摄像机类（键盘/鼠标控制）
│   ├── ParticleSystem.h        # 粒子系统类声明
│   ├── ParticleSystem.cpp      # 粒子系统实现
│   └── glad.c                  # (由 FetchContent glad 目标自动生成，无需手动放置)
├── shaders/
│   ├── object.vs               # 地形/物体冯氏光照顶点着色器
│   ├── object.fs               # 地形/物体冯氏光照片元着色器
│   ├── skybox.vs               # 动态天空盒顶点着色器
│   ├── skybox.fs               # 动态天空盒片元着色器（按高度+时间渐变）
│   ├── particle.vs             # 粒子系统顶点着色器
│   └── particle.fs             # 粒子系统片元着色器（雨条/雪点）
└── .trae/documents/            # 方案文档（本文件所在目录）
```

## 四、技术栈与依赖 (Tech Stack & Dependencies)

所有依赖均通过 FetchContent 在 CMake 配置阶段自动下载：

| 依赖 | 版本/Tag | 用途 | FetchContent 来源 |
|------|---------|------|------------------|
| GLFW | 3.4 | 窗口与输入 | https://github.com/glfw/glfw.git |
| GLM | 1.0.1 | 数学运算库 | https://github.com/g-truc/glm.git |
| GLAD | v0.1.36 | OpenGL 函数加载器 | https://github.com/Dav1dde/glad.git |
| Dear ImGui | v1.90.4 | 调试 GUI 面板 | https://github.com/ocornut/imgui.git |

> 说明：GLAD 使用 v1（而非 glad2）以匹配提示词中 `#include <glad/glad.h>` 的写法，其 CMake 目标会自动生成 `glad.c`，**无需手动将 glad.c 放入 src/**。

## 五、实施步骤 (Proposed Changes)

实施分为三阶段，与提示词 1-7 一一对应。每个阶段完成后可独立编译运行验证。

### 阶段一：基础环境与架构搭建（提示词 1-3）

#### 步骤 1.1：编写 `CMakeLists.txt`
- **文件**：`d:\Project\weather\CMakeLists.txt`（新建）
- **做什么**：创建主构建脚本，配置 C++17 标准，使用 FetchContent 拉取 GLFW/GLM/GLAD/ImGui 四个依赖。
- **怎么做**：
  - `cmake_minimum_required(VERSION 3.14)`，`project(WeatherSystem CXX)`，`set(CMAKE_CXX_STANDARD 17)`
  - 使用 `FetchContent_Declare + FetchContent_MakeAvailable` 拉取四个依赖
  - GLAD：`set(GLAD_PROFILE CORE)` `set(GLAD_API gl=3.3)` 后 `add_subdirectory` 生成 `glad` 静态库
  - ImGui：因其无官方 CMakeLists，需手动 `add_library(imgui STATIC ...)` 列出 `imgui.cpp/imgui_draw.cpp/imgui_tables.cpp/imgui_widgets.cpp` + `backends/imgui_impl_glfw.cpp` + `backends/imgui_impl_opengl3.cpp`，并链接 GLFW
  - 主可执行目标 `weather_system`：包含 `src/` 下所有 .cpp，链接 `glfw glfw3dll glad glm imgui`，包含目录添加 `glad/include`、`imgui`、`imgui/backends`
  - 使用 `configure_file` 或 `add_custom_command` 确保 shaders 目录可被访问（实际使用相对路径 `${CMAKE_SOURCE_DIR}/shaders/`）
- **为什么**：奠定整个项目构建基础，统一依赖版本，避免环境差异。

#### 步骤 1.2：编写 `src/Shader.h`
- **文件**：`d:\Project\weather\src\Shader.h`（新建）
- **做什么**：实现 Shader 工具类，支持从文件读取 .vs/.fs 并编译链接。
- **怎么做**：
  - 类 `Shader`：构造函数接收 vertexPath、fragmentPath 字符串
  - 私有方法 `checkCompileErrors(GLuint, std::string type)` 用 `glGetShaderInfoLog` / `glGetProgramInfoLog` 捕获错误，通过 `std::cerr` 输出
  - 使用 `std::ifstream` + `std::stringstream` 读取着色器源码
  - `use()` 方法调用 `glUseProgram(ID)`
  - Uniform 设置方法：`setBool`、`setInt`、`setFloat`、`setVec3`（接收 `glm::vec3`）、`setMat4`（接收 `glm::mat4`），通过 `glGetUniformLocation` + 对应 `glUniform*`
- **为什么**：封装 GLSL 程序管理，后续所有渲染对象复用。

#### 步骤 1.3：编写 `src/Camera.h`
- **文件**：`d:\Project\weather\src\Camera.h`（新建）
- **做什么**：实现 FPS 摄像机类。
- **怎么做**：
  - 枚举 `Camera_Movement { FORWARD, BACKWARD, LEFT, RIGHT }`
  - 类 `Camera`：属性 Position、Front、Up、Right、WorldUp（`glm::vec3`）、Yaw、Pitch、MovementSpeed、MouseSensitivity、Zoom（`float`）
  - 私有方法 `updateCameraVectors()` 根据 Yaw/Pitch 计算 Front 并叉乘得 Right、Up
  - `GetViewMatrix()` 返回 `glm::lookAt(Position, Position + Front, Up)`
  - `ProcessKeyboard(direction, deltaTime)`：按速度 `MovementSpeed * deltaTime` 沿对应方向移动 Position
  - `ProcessMouseMovement(xoffset, yoffset, constrainPitch=true)`：更新 Yaw/Pitch，限制 Pitch ∈ [-89°, 89°]
  - `ProcessMouseScroll(yoffset)`：调整 Zoom（45° 范围内）
- **为什么**：提供第一人称漫游能力，是场景观察的基础。

#### 步骤 1.4：编写 `src/main.cpp` 骨架
- **文件**：`d:\Project\weather\src\main.cpp`（新建）
- **做什么**：实现程序入口、GLFW 初始化、窗口创建、GLAD 加载、基础渲染循环。
- **怎么做**：
  - 包含 `<glad/glad.h>`、`<GLFW/glfw3.h>`、`<glm/glm.hpp>` 等，引入 `Shader.h`、`Camera.h`
  - `framebuffer_size_callback(window, width, height)` 调用 `glViewport`
  - `processInput(window)`：ESC 退出
  - `main()`：
    - `glfwInit()`，`glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3)` / `MINOR, 3` / `OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE)`
    - `glfwCreateWindow(1280, 720, "动态天气与昼夜交替系统", NULL, NULL)`
    - `glfwMakeContextCurrent`，`glfwSetFramebufferSizeCallback`
    - `gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)`
    - `glEnable(GL_DEPTH_TEST)`
    - 渲染循环：`glClearColor(0.1f, 0.1f, 0.1f, 1.0f)` + `glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT)`，`glfwSwapBuffers`，`glfwPollEvents`
- **为什么**：项目运行入口与渲染主框架。

#### 阶段一验证
- 运行 `cmake -B build && cmake --build build` 应成功编译
- 执行程序应显示 1280×720 深灰色窗口，ESC 可退出

---

### 阶段二：昼夜交替与核心场景（提示词 4-5）

#### 步骤 2.1：编写基础着色器 `shaders/object.vs` 与 `shaders/object.fs`
- **文件**：`d:\Project\weather\shaders\object.vs`、`shaders\object.fs`（新建）
- **做什么**：实现冯氏光照模型，接收平行光参数。
- **怎么做**：
  - `object.vs`：
    - `layout (location = 0) in vec3 aPos;` `location=1 in vec3 aNormal;` `location=2 in vec2 aTexCoords;`
    - `uniform mat4 model, view, projection;`
    - 输出 `vs_out.FragPos = vec3(model * vec4(aPos, 1.0))`、`vs_out.Normal = mat3(transpose(inverse(model))) * aNormal`、`vs_out.TexCoords`
    - `gl_Position = projection * view * model * vec4(aPos, 1.0)`
  - `object.fs`：
    - 接收 `vs_out` 结构体
    - `uniform vec3 lightDir;` `uniform vec3 lightColor;` `uniform vec3 viewPos;` `uniform vec3 objectColor;`
    - 计算 ambient（`0.1 * lightColor`）、diffuse（`max(dot(N, L), 0)`）、specular（`pow(max(dot(R, V), 0), 32)`）
    - 输出 `FragColor = vec4(ambient + diffuse + specular, 1.0) * objectColor`

#### 步骤 2.2：在 `main.cpp` 中绘制地形网格
- **文件**：`d:\Project\weather\src\main.cpp`（修改）
- **做什么**：生成地形顶点数据，配置 VAO/VBO，在渲染循环中传递 MVP 矩阵。
- **怎么做**：
  - 用嵌套循环生成 N×N 网格顶点（如 100×100），每个顶点含 position(3)、normal(3, 默认 (0,1,0))、texCoords(2)，共 8 floats
  - 生成索引数组用 `GL_TRIANGLES` 绘制（或直接用 `GL_TRIANGLES` 不带索引，每两个三角形 6 顶点）
  - 配置 VAO/VBO：`glGenVertexArrays`/`glGenBuffers`，`glBufferData` 上传，`glVertexAttribPointer` 配置三个属性
  - 渲染循环中：`projection = glm::perspective(glm::radians(camera.Zoom), 1280.0f/720.0f, 0.1f, 100.0f)`，`view = camera.GetViewMatrix()`，`model = glm::mat4(1.0f)`
  - `objectShader.use()`，`setMat4("projection"/"view"/"model")`，`setVec3("viewPos", camera.Position)`，`drawCall`

#### 步骤 2.3：编写天空盒着色器 `shaders/skybox.vs` 与 `shaders/skybox.fs`
- **文件**：`d:\Project\weather\shaders\skybox.vs`、`shaders\skybox.fs`（新建）
- **做什么**：纯色渐变天空盒，根据顶点 Y 值与时间动态着色。
- **怎么做**：
  - `skybox.vs`：`in vec3 aPos;` `uniform mat4 view, projection;`，`gl_Position = projection * view * vec4(aPos, 1.0)`，输出 `vs_out.LocalPos = aPos;`（保留原始位置用于颜色计算）
  - `skybox.fs`：接收 LocalPos，`uniform vec3 topColor;` `uniform vec3 bottomColor;` `uniform float timeOfDay;`
    - 按 `aPos.y` 归一化（[-1,1] → [0,1]）作为插值因子 `t`
    - `FragColor = vec4(mix(bottomColor, topColor, t), 1.0)`

#### 步骤 2.4：在 `main.cpp` 中实现昼夜交替逻辑
- **文件**：`d:\Project\weather\src\main.cpp`（修改）
- **做什么**：维护 `timeOfDay` 全局变量，动态计算太阳方向与天空颜色，驱动光照。
- **怎么做**：
  - 全局 `float timeOfDay = 0.0f;`，渲染循环中 `timeOfDay += deltaTime * 0.3f;` 并 `if (timeOfDay > 2*PI) timeOfDay -= 2*PI;`
  - 太阳方向：`glm::vec3 lightDir = glm::normalize(glm::vec3(sin(timeOfDay), cos(timeOfDay), 0.0f));`
  - 太阳高度因子：`float sunHeight = max(cos(timeOfDay), 0.0f);`（正午1，地平线0，深夜负值归零）
  - 天空颜色计算（基于 `sunHeight` 插值）：
    - 深夜（sunHeight≈0）：topColor=(0.02,0.02,0.1)，bottomColor=(0,0,0)
    - 清晨/傍晚（sunHeight 中等且接近地平线）：橙红色 topColor=(1.0,0.6,0.3)
    - 正午（sunHeight≈1）：蔚蓝色 topColor=(0.3,0.6,1.0)
    - 用 `glm::mix` 在三个关键状态间插值
  - 光照强度：`float lightIntensity = sunHeight;`（深夜几乎为0）
  - 光色：`vec3 lightColor = vec3(1.0) * lightIntensity;` 傍晚偏暖可加 `+ vec3(0.3,0.1,0.0)*(1-sunHeight)`
  - `glClearColor(bottomColor.r, bottomColor.g, bottomColor.b, 1.0)`
  - 绘制天空盒（一个 2×2×2 立方体，`glDepthMask(GL_FALSE)` + `glDepthFunc(GL_LEQUAL)`，绘制后恢复）
  - 传 Uniform 给 `object.fs`：`setVec3("lightDir", lightDir)`、`setVec3("lightColor", lightColor * lightIntensity)`

#### 阶段二验证
- 运行程序，应看到地形网格被动态光照照亮
- 天空颜色随时间从黑→橙红→蓝→橙红→黑循环
- 地面光照强度与天空同步变化（正午亮、深夜暗）

---

### 阶段三：天气粒子系统与高级交互（提示词 6-7）

#### 步骤 3.1：编写 `src/ParticleSystem.h` 与 `src/ParticleSystem.cpp`
- **文件**：`d:\Project\weather\src\ParticleSystem.h`、`src\ParticleSystem.cpp`（新建）
- **做什么**：高性能粒子系统，支持雨/雪切换。
- **怎么做**：
  - `ParticleSystem.h`：
    - 结构体 `Particle { glm::vec3 Position, Velocity; glm::vec4 Color; float Life; float Type; }`（Type: 0=雨, 1=雪）
    - 类 `ParticleSystem`：私有 `std::vector<Particle> particles;` `unsigned int VAO, VBO;` `int amount;`
    - `ParticleSystem(int amount = 5000)`
    - `void Init()`：在摄像机上方区域 Y∈[10,20]，X/Z∈[cameraPos.x-15, +15] 随机生成
    - `void Update(float deltaTime, glm::vec3 cameraPos, int weatherType)`：
      - 雨滴：`Position.y -= 20.0f * deltaTime`（快速下落），Life 衰减
      - 雪花：`Position.y -= 3.0f * deltaTime`（慢速），`Position.x/z += sin/random * 0.5f * deltaTime`（抖动）
      - Y<0 或 Life<=0 时 Respawn：`Position = cameraPos + randomOffset; Position.y = 20.0f;`
      - 仅更新对应 weatherType 的粒子（另一类型 Life 设为 0 不渲染）
    - `void Draw(Shader& shader)`：更新 VBO 数据，`glDrawArrays(GL_POINTS, 0, amount)`
    - `~ParticleSystem()`：清理 VAO/VBO
  - `ParticleSystem.cpp`：实现上述方法
    - 雨滴粒子：`Velocity = vec3(0, -20, 0)`，雨 Type=0
    - 雪花粒子：`Velocity = vec3(0, -3, 0)`，雪 Type=1
    - 使用 `glBufferData(GL_ARRAY_BUFFER, amount*sizeof(Particle)*sizeof(float)*11, NULL, GL_DYNAMIC_DRAW)` 预分配
    - 每帧 `glBufferSubData` 更新

#### 步骤 3.2：编写粒子着色器 `shaders/particle.vs` 与 `shaders/particle.fs`
- **文件**：`d:\Project\weather\shaders\particle.vs`、`shaders\particle.fs`（新建）
- **做什么**：根据粒子类型设置点大小，片元渲染为半透明。
- **怎么做**：
  - `particle.vs`：
    - `layout(location=0) in vec3 aPos;` `in vec4 aColor;` `in float aType;`
    - `uniform mat4 projection, view;`
    - `out vec4 Color;` `out float Type;`
    - `gl_Position = projection * view * vec4(aPos, 1.0)`
    - `if (aType < 0.5) gl_PointSize = 8.0; else gl_PointSize = 12.0;`（雨小雪大）
  - `particle.fs`：
    - `in vec4 Color;` `in float Type;`
    - 用 `gl_PointCoord` 判断是否在点圆内：雨滴绘制为竖直短线条（`gl_PointCoord.y < 0.3` 才显示），雪花绘制为圆点
    - 输出半透明颜色：`FragColor = vec4(Color.rgb, 0.6);`

#### 步骤 3.3：在 `main.cpp` 中集成粒子系统与键盘交互
- **文件**：`d:\Project\weather\src\main.cpp`（修改）
- **做什么**：实例化 ParticleSystem，绑定键盘事件 1/2/3 切换天气，空格暂停时间。
- **怎么做**：
  - 全局变量：`int currentWeather = 0;`（0=晴天，1=雨，2=雪）`bool timePaused = false;`
  - `processInput` 中：
    - `glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS` → `currentWeather = 0`
    - `GLFW_KEY_2` → `currentWeather = 1`
    - `GLFW_KEY_3` → `currentWeather = 2`
    - `GLFW_KEY_SPACE`（带边沿检测防止连按）→ `timePaused = !timePaused`
    - WASD 调用 `camera.ProcessKeyboard`，绑定鼠标回调调用 `ProcessMouseMovement`、滚轮回调调用 `ProcessMouseScroll`
  - 渲染循环中：
    - `if (!timePaused) timeOfDay += deltaTime * 0.3;`
    - `if (currentWeather != 0) { particleSystem.Update(deltaTime, camera.Position, currentWeather); particleShader.use(); particleSystem.Draw(particleShader); }`
  - 启用混合：`glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);`（粒子半透明）

#### 步骤 3.4：集成 Dear ImGui 调试面板
- **文件**：`d:\Project\weather\src\main.cpp`（修改，含 ImGui 初始化/循环/清理）
- **做什么**：在 CMake 已配置 ImGui 基础上，初始化 ImGui 并渲染调试窗口。
- **怎么做**：
  - 包含 `imgui.h`、`imgui_impl_glfw.h`、`imgui_impl_opengl3.h`，`#include "imgui.h"`
  - 初始化（GLAD 加载后）：
    ```
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    ```
  - 渲染循环中（绘制场景前）：
    ```
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGui::Begin("调试面板");
    ImGui::SliderFloat("timeOfDay", &timeOfDay, 0.0f, 6.28318f);
    const char* items[] = {"晴天","雨天","雪天"};
    ImGui::Combo("天气", &currentWeather, items, 3);
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::End();
    ImGui::Render();
    // ... 原场景绘制 ...
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    ```
  - 退出前清理：`ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();`

#### 阶段三验证
- 按 1/2/3 键应切换晴天/雨天/雪天，雨天见雨条下落、雪天见雪花飘落
- 按空格暂停时间流逝，天空与光照停止变化
- ImGui 面板应显示在左上角，滑块拖动可实时调整 timeOfDay，下拉框切换天气，FPS 实时更新

## 六、假设与决策 (Assumptions & Decisions)

1. **依赖网络**：FetchContent 首次配置需访问 GitHub，假设构建环境可联网。如离线可改为本地 `add_subdirectory(third_party/xxx)`。
2. **GLAD 版本**：使用 glad v1（v0.1.36 tag）+ `#include <glad/glad.h>` 写法，CMake 自动生成 glad.c，**不需要手动放置 glad.c 到 src/**（与原提示词 1 的假设略有调整，但更优雅）。
3. **ImGui 后端**：使用 `imgui_impl_glfw.cpp` + `imgui_impl_opengl3.cpp` 后端，对应 OpenGL 3.3。
4. **地形绘制方式**：使用不带索引的 `GL_TRIANGLES` 直接绘制（每 6 顶点组成 1 个 quad），简化实现。也可后续改为索引绘制。
5. **天空盒实现**：使用一个 2×2×2 立方体 + 渐变着色器，而非传统 cubemap 纹理。绘制时关闭深度写入、用 `GL_LEQUAL` 深度测试。
6. **粒子渲染**：使用 `GL_POINTS` + `gl_PointSize`，简单高效。如显卡不支持大点大小，可降级为 instanced quad。
7. **窗口分辨率**：固定 1280×720，按提示词要求。
8. **C++ 标准**：C++17。

## 七、验证步骤 (Verification Steps)

每阶段完成后执行以下检查：

### 阶段一验证
- [ ] `cmake -B build && cmake --build build --config Debug` 编译无错误
- [ ] 运行 `build\Debug\weather_system.exe` 显示 1280×720 深灰色窗口
- [ ] ESC 键可正常关闭窗口
- [ ] 控制台无 GLSL 编译/链接错误输出

### 阶段二验证
- [ ] 场景中显示地形网格，可见冯氏光照效果
- [ ] 天空颜色随时间循环变化（黑→橙红→蓝→橙红→黑）
- [ ] 地面光照与天空同步：正午明亮、深夜接近黑暗
- [ ] 摄像机 WASD + 鼠标可自由漫游

### 阶段三验证
- [ ] 按 1 键晴天（无粒子）、2 键雨天（雨条下落）、3 键雪天（雪花飘落）
- [ ] 空格键暂停/恢复时间流逝
- [ ] ImGui 面板左上角显示，不遮挡主场景
- [ ] ImGui 滑块拖动实时改变 timeOfDay，下拉框切换天气，FPS 显示正确
- [ ] 粒子半透明效果正确（雨条竖直、雪花圆点）

### 最终交付检查
- [ ] 项目根目录 `.gitignore` 忽略 `build/`、`*.obj`、`.vs/` 等
- [ ] CMake 一键构建成功（联网环境）
- [ ] 三大核心功能（昼夜、天气、交互）全部可用
- [ ] 答辩演示流程通畅：启动→观察昼夜→切雨→切雪→ImGui 调参
