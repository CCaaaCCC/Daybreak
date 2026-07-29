# 外部 OBJ 模型集成计划（方案 A：程序化生成 OBJ）

> 创建时间：2026-07-08
> 目标：用 tinyobjloader 加载外部 OBJ 模型替换现有的程序化几何体（树干/树冠/岩石），并新增建筑（小木屋）模型，提升场景视觉丰富度。
> 方案：由助手直接生成纯文本 OBJ + MTL 文件（方案 A），无需用户手动下载模型。

---

## 1. 概述

当前场景的装饰物（树/岩石）由 `Geometry.h` 中的 `generateCylinder`/`generateCone`/`generateIcosphere` 程序化生成，形状单一且无法体现"外部模型加载"能力。本计划引入 tinyobjloader 库，加载手写 OBJ/MTL 模型文件，替换现有装饰物几何体，并新增小木屋建筑模型。

**核心决策（已与用户确认）：**
- 模型类型：树 / 岩石 / 建筑（小木屋）
- 加载库：tinyobjloader（单头文件，轻量）
- 模型来源：方案 A — 助手程序化生成 OBJ/MTL 文本文件

**关键约束（来自 ai-context.md）：**
- 顶点格式统一为 8 floats：`[pos(3) + normal(3) + texcoord(2)]`
- `decoration.fs` 已有 `objectColor` uniform，MTL 的 `Kd` 颜色可直接映射，**着色器无需修改**
- `shadow_depth.vs/fs` 的 `isTerrain` uniform 区分地形/装饰物，模型走 `isTerrain=false` 分支

---

## 2. 当前状态分析

### 2.1 装饰物几何体创建（[main.cpp:510-554](file:///d:/Project/weather/src/main.cpp#L510-L554)）

```cpp
// setupVAO lambda（8-float stride，pos/normal/texcoord）
auto setupVAO = [](unsigned int& VAO, unsigned int& VBO, const std::vector<float>& verts) { ... };

std::vector<float> trunkVerts, crownVerts;
generateCylinder(trunkVerts, 0.3f, 2.0f, 8);
generateCone(crownVerts, 1.5f, 3.0f, 8);
// trunkVAO/VBO, crownVAO/VBO + vertex counts

std::vector<float> rockVerts;
generateIcosphere(rockVerts, 0.5f, 1);
// rockVAO/VBO + vertex count
```

### 2.2 实例生成（[main.cpp:603-647](file:///d:/Project/weather/src/main.cpp#L603-L647)）

```cpp
struct DecorationInstance { glm::mat4 model; glm::vec3 color; };
std::vector<DecorationInstance> treeInstances;  // 20 棵，scale 0.8-1.5
std::vector<DecorationInstance> rockInstances;  // 30 块，scale 0.56-1.05，灰度 0.4-0.8
std::mt19937 rng(42);  // 固定种子
```

### 2.3 阴影 pass 装饰物渲染（[main.cpp:737-754](file:///d:/Project/weather/src/main.cpp#L737-L754)）

分三次循环：`trunkVAO`/`crownVAO`/`rockVAO`，每次 `setMat4("model")` + `glDrawArrays`。

### 2.4 主场景装饰物渲染（[main.cpp:827-861](file:///d:/Project/weather/src/main.cpp#L827-L861)）

`decorationShader`，分三组绘制，每组循环实例设置 `model` + `objectColor`（树干棕/树冠绿/岩石灰）。

### 2.5 Cleanup（[main.cpp:955-960](file:///d:/Project/weather/src/main.cpp#L955-L960)）

`glDeleteVertexArrays/Buffers` 删除 trunk/crown/rock 的 VAO/VBO。

### 2.6 Shader.h setter 可用性

已确认 [Shader.h](file:///d:/Project/weather/src/Shader.h) 提供 `setBool/setInt/setFloat/setVec3/setMat4`，满足 Model::draw 需求。

---

## 3. 实施步骤

### 步骤 1：修改 CMakeLists.txt — 添加 tinyobjloader 依赖

**文件：** [CMakeLists.txt](file:///d:/Project/weather/CMakeLists.txt)

在 miniaudio 之后（第 71 行后）添加 tinyobjloader FetchContent：

```cmake
# ---------- tinyobjloader ----------
FetchContent_Declare(
    tinyobjloader
    GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
    GIT_TAG v2.0.0rc9
)
FetchContent_MakeAvailable(tinyobjloader)
```

在 `add_executable` 源文件列表中添加 `src/ModelLoader.cpp`：

```cmake
add_executable(weather_system
    src/main.cpp
    src/ParticleSystem.cpp
    src/AudioEngine.cpp
    src/ModelLoader.cpp
)
```

在 `target_include_directories` 添加 `${tinyobjloader_SOURCE_DIR}`。

在 `target_compile_definitions` 添加 `MODEL_DIR="${CMAKE_SOURCE_DIR}/models"`，与 `SHADER_DIR` 模式一致。

### 步骤 2：生成 OBJ/MTL 模型文件

**目录：** 新建 `models/`

每个模型一对文件（`.obj` + `.mtl`）。OBJ 顶点格式：`v`/`vn`/`vt`/`f v/vt/vn`。所有面已三角化。

#### 2.1 `models/tree.obj` + `models/tree.mtl`

匹配当前尺寸：树干圆柱（r=0.3, h=2.0, 8 段）+ 树冠圆锥（r=1.5, h=3.0, 8 段，y=2..5）。

- 2 个材质组：`trunk_mat`（Kd 0.35 0.20 0.10，棕色）、`crown_mat`（Kd 0.25 0.50 0.15，绿色）
- 顶点数：树干 ~72（8段×9三角形×3），树冠 ~24（8段×1三角形×3，侧面）

#### 2.2 `models/rock.obj` + `models/rock.mtl`

匹配当前 icosphere（r=0.5, subdiv=1, 20 面）。

- 1 个材质：`rock_mat`（Kd 0.60 0.60 0.60，灰色）
- 顶点数：60（20面×3）
- **权衡：** 改用 MTL 统一灰色，放弃现有 `grayDist(0.4,0.8)` 的逐实例灰度变化（视觉差异细微，换取简洁的材质驱动设计）

#### 2.3 `models/cabin.obj` + `models/cabin.mtl`（新增建筑）

低多边形小木屋：立方体主体（3×2×3，y=0..2）+ 三棱柱屋顶（y=2..3.5，屋脊沿 X 轴）。

- 2 个材质：`wall_mat`（Kd 0.55 0.35 0.18，木墙）、`roof_mat`（Kd 0.35 0.12 0.08，深色屋顶）
- 顶点数：主体 36（12三角形×3）+ 屋顶 ~18（6三角形×3）

### 步骤 3：新建 ModelLoader.h / ModelLoader.cpp

**文件：** `src/ModelLoader.h`（新建）、`src/ModelLoader.cpp`（新建）

#### ModelLoader.h

```cpp
#ifndef MODEL_LOADER_H
#define MODEL_LOADER_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Shader;  // 前向声明，避免循环 include

struct Mesh {
    unsigned int VAO = 0, VBO = 0;
    unsigned int vertexCount = 0;
    glm::vec3 diffuseColor = glm::vec3(1.0f);  // 来自 MTL Kd
};

struct Model {
    std::vector<Mesh> meshes;
    bool loadFromFile(const std::string& objPath, const std::string& mtlBaseDir);
    void draw(const Shader& shader, const glm::mat4& model) const;         // 设置 model + objectColor(每 mesh)
    void drawShadow(const Shader& shadowShader, const glm::mat4& model) const;  // 仅设置 model，绘制深度
    void cleanup();
};

#endif
```

#### ModelLoader.cpp

- `#define TINYOBJLOADER_IMPLEMENTATION` + `#include "tiny_obj_loader.h"`（实现仅放此编译单元）
- `#include "Shader.h"` + `#include "ModelLoader.h"`

**loadFromFile 逻辑：**
1. 调用 `tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, objPath, mtlBaseDir, true)`（triangulate=true）
2. 按 (shape, material_id) 分桶面，每个材质一个 Mesh
3. 对每个桶：遍历面的 3 个顶点，从 `attrib.vertices/normals/texcoords` 取数据，交错为 8-float 顶点
4. 创建 VAO/VBO，配置 `location=0(pos),1(normal),2(texcoord)`，stride=8 floats（与现有 setupVAO 一致）
5. 从 `materials[mat_id].diffuse[3]` 取 Kd 存入 `mesh.diffuseColor`

**draw 逻辑：**
```cpp
void Model::draw(const Shader& shader, const glm::mat4& model) const {
    shader.setMat4("model", model);
    for (const auto& mesh : meshes) {
        shader.setVec3("objectColor", mesh.diffuseColor);
        glBindVertexArray(mesh.VAO);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
    }
    glBindVertexArray(0);
}
```

**drawShadow 逻辑：**
```cpp
void Model::drawShadow(const Shader& shader, const glm::mat4& model) const {
    shader.setMat4("model", model);
    for (const auto& mesh : meshes) {
        glBindVertexArray(mesh.VAO);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
    }
    glBindVertexArray(0);
}
```

**cleanup：** 遍历 meshes 删除 VAO/VBO。

### 步骤 4：修改 main.cpp

**文件：** [src/main.cpp](file:///d:/Project/weather/src/main.cpp)

#### 4.1 include 区（第 23 行后）

```cpp
#include "ModelLoader.h"
```

添加 `MODEL_DIR` fallback（仿 `SHADER_DIR`）：
```cpp
#ifndef MODEL_DIR
#define MODEL_DIR "models"
#endif
```

#### 4.2 替换几何体创建（第 510-554 行）

删除 `setupVAO` lambda、`trunkVerts/crownVerts/rockVerts` 生成、`trunkVAO/crownVAO/rockVAO` 及 vertexCount 变量。

替换为：
```cpp
// ----- Load external OBJ models -----
Model treeModel, rockModel, cabinModel;
if (!treeModel.loadFromFile(MODEL_DIR "/tree.obj", MODEL_DIR)) {
    std::cerr << "Failed to load tree.obj\n";
}
if (!rockModel.loadFromFile(MODEL_DIR "/rock.obj", MODEL_DIR)) {
    std::cerr << "Failed to load rock.obj\n";
}
if (!cabinModel.loadFromFile(MODEL_DIR "/cabin.obj", MODEL_DIR)) {
    std::cerr << "Failed to load cabin.obj\n";
}
```

保留 `decorationShader` 与 `shadowDepthShader` 不变。

#### 4.3 新增 cabin 实例（第 647 行后，岩石生成之后）

```cpp
// ----- Generate cabin instances -----
std::vector<DecorationInstance> cabinInstances;
// 避开水面区域（水面中心 (-10, -0.5, 5)，尺寸 30×20 → x∈[-25,5], z∈[-5,15]）
// 小木屋放置在 x∈[7,20], z∈[-18,18] 的陆地区域
std::uniform_real_distribution<float> cabinXDist(7.0f, 20.0f);
std::uniform_real_distribution<float> cabinZDist(-18.0f, 18.0f);
std::uniform_real_distribution<float> cabinScaleDist(0.9f, 1.3f);
for (int i = 0; i < 5; i++) {
    float x = cabinXDist(rng);
    float z = cabinZDist(rng);
    float scale = cabinScaleDist(rng);
    float rotation = rotDist(rng);
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(x, 0.0f, z));
    model = glm::rotate(model, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, glm::vec3(scale));
    cabinInstances.push_back({model, glm::vec3(0.0f)});  // 颜色由 MTL 材质决定
}
```

> `DecorationInstance.color` 字段对树/木屋不再使用（颜色来自 MTL），仅保留结构兼容。岩石也改用 MTL 统一灰色。

#### 4.4 阴影 pass 装饰物（第 737-754 行）

替换三段 `glBindVertexArray + for` 循环为：
```cpp
shadowDepthShader.setBool("isTerrain", false);
for (const auto& inst : treeInstances)  treeModel.drawShadow(shadowDepthShader, inst.model);
for (const auto& inst : rockInstances)  rockModel.drawShadow(shadowDepthShader, inst.model);
for (const auto& inst : cabinInstances) cabinModel.drawShadow(shadowDepthShader, inst.model);
```

#### 4.5 主场景装饰物渲染（第 827-861 行）

替换三组 `glBindVertexArray + for + setVec3("objectColor")` 为：
```cpp
decorationShader.use();
// ... 保留现有公共 uniform 设置（view/projection/lightDir/lightColor/viewPos/fogColor/fogDensity/lightSpaceMatrix/shadowMap）...
for (const auto& inst : treeInstances)  treeModel.draw(decorationShader, inst.model);
for (const auto& inst : rockInstances)  rockModel.draw(decorationShader, inst.model);
for (const auto& inst : cabinInstances) cabinModel.draw(decorationShader, inst.model);
```

> `Model::draw` 内部按 mesh 设置 `objectColor`（来自 MTL Kd），无需外部传入颜色。

#### 4.6 Cleanup（第 955-960 行）

删除 trunk/crown/rock 的 `glDeleteVertexArrays/Buffers`，替换为：
```cpp
treeModel.cleanup();
rockModel.cleanup();
cabinModel.cleanup();
```

### 步骤 5：编译验证

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake --build build -j
```

预期：tinyobjloader FetchContent 首次拉取，编译通过，生成 `weather_system.exe`。

### 步骤 6：运行验证

```powershell
.\build\weather_system.exe
```

检查项：
- 场景中 20 棵树（棕色树干 + 绿色树冠）、30 块岩石（灰色）、5 个小木屋（木墙 + 深色屋顶）正常显示
- 装饰物在昼夜光照下颜色变化正常，深夜最低环境光可见
- 阴影正确投影（树/岩石/木屋）
- 雾效正常作用于装饰物
- 切换雨天/雪天：粒子、雾密度、雪积累表现不变
- 无 OpenGL 报错或崩溃

### 步骤 7：更新 ai-context.md 文档

**文件：** [.trae/rules/ai-context.md](file:///d:/Project/weather/.trae/rules/ai-context.md)

更新内容：
- 依赖表添加 tinyobjloader v2.0.0rc9
- 功能矩阵"场景装饰物"行更新为：外部 OBJ 模型（树/岩石/小木屋）+ tinyobjloader 加载
- 项目结构添加 `src/ModelLoader.h/.cpp`、`models/` 目录及 OBJ/MTL 文件
- 关键参数表：树木 20 / 岩石 30 / 木屋 5
- 新增 uniform 说明：decoration 的 objectColor 由 MTL Kd 驱动
- 变更历史添加 2026-07-08 外部 OBJ 模型集成条目

---

## 4. 假设与决策

| 决策 | 理由 |
|------|------|
| tinyobjloader v2.0.0rc9（单头文件） | 轻量、无外部依赖、API 稳定 |
| OBJ 文件由助手程序化生成（方案 A） | 用户选择；低多边形模型顶点少，纯文本可手写 |
| 保留 `Geometry.h` 不删除 | 避免范围蔓延；文件未被引用即可，删除属可选清理 |
| 岩石放弃逐实例灰度变化 | 简化设计，统一由 MTL Kd 驱动颜色；视觉差异细微 |
| 小木屋 5 个，避开水面区域 | 建筑应落在陆地上；5 个足以丰富场景 |
| 着色器不修改 | `decoration.fs` 已有 `objectColor`，`shadow_depth` 已有 `isTerrain` |
| 顶点格式与现有 setupVAO 完全一致（8 floats） | 复用 location 0/1/2 绑定，无需改 attrib 配置 |

---

## 5. 风险与回退

| 风险 | 缓解 |
|------|------|
| tinyobjloader v2.0.0rc9 tag 拉取失败 | 回退到 release 标签 `v1.0.6`（API 兼容） |
| OBJ 法线计算错误导致光照异常 | 生成时按面法线（flat shading），与现有 icosphere 风格一致 |
| MTL 路径加载失败 | `loadFromFile` 返回 false，main.cpp 打印 stderr 警告但继续运行（无模型可见但不崩溃） |
| 编译错误（tinyobjloader 宏冲突） | `TINYOBJLOADER_IMPLEMENTATION` 仅放 ModelLoader.cpp 单一编译单元 |

---

## 6. 验证清单

- [ ] CMake 配置成功，tinyobjloader 拉取完成
- [ ] 编译零错误零警告
- [ ] 运行无崩溃，3 类模型正常显示
- [ ] 昼夜光照、阴影、雾效作用于模型
- [ ] 天气切换（晴/雨/雪）功能不退化
- [ ] ai-context.md 文档更新
