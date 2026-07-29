# 卡通风格外部模型集成计划

> 创建时间：2026-07-08
> 目标：用 Kenney Assets 的卡通低多边形模型替换当前写实/手写 OBJ 模型，使装饰物风格与场景一致。

---

## 1. 上下文

此前已用 tinyobjloader 加载手写的低多边形 OBJ 模型（[models/tree.obj](file:///d:/Project/weather/models/tree.obj)、[rock.obj](file:///d:/Project/weather/models/rock.obj)、[cabin.obj](file:///d:/Project/weather/models/cabin.obj)）。用户反馈风格偏真实，希望改用卡通风格。

**已确认方案**：Kenney Assets（CC0 卡通低多边形）+ tinygltf/tinyobjloader 混合加载：
- 树/岩石：Nature Kit 的 OBJ（MTL 纯色材质，无需贴图）
- 小木屋：City Kit Suburban 的 GLB（需要 `Textures/colormap.png`）
- 由助手直接下载模型文件到仓库

---

## 2. 推荐方案

### 2.1 加载库：tinygltf

| 维度 | tinygltf | assimp |
|------|---------|--------|
| 体积/依赖 | header-only，体积极小 | 源码多、编译慢 |
| 格式支持 | 仅 glTF/GLB，正好匹配 | 支持多种格式但过重 |
| FetchContent | 单条声明即可 | CMake 配置繁琐 |

选择 **tinygltf** 用于 GLB 加载；树/岩石仍用 **tinyobjloader** 加载 OBJ。tinygltf 源码目录已包含 `stb_image.h`，不额外引入 stb 仓库以避免重复定义。

### 2.2 模型来源：Kenney Assets（CC0，可商用，卡通低多边形风格）

为匹配现有程序化低多边形/风格化场景，改用 **Kenney Assets** 的卡通低多边形模型。

| 用途 | 资源包 | 选用模型 | 加载格式 |
|------|--------|---------|---------|
| 树 | Nature Kit | `tree_pineDefaultA` | OBJ + MTL（纯色） |
| 岩石 | Nature Kit | `rock_largeA` | OBJ + MTL（纯色） |
| 小木屋 | City Kit Suburban | `building-type-a` | GLB + `Textures/colormap.png` |

Kenney 资源特点：
- CC0 许可，可自由用于课程作业
- 提供 `.obj`、`.fbx`、`.glb` 三种格式
- 自带小块纹理图集（texture atlas），风格统一、色彩明快
- 面数低、顶点规则，适合 OpenGL 3.3

存放目录结构：
```
models/
├── tree.obj / tree.mtl      # Nature Kit tree_pineDefaultA（OBJ，MTL 纯色）
├── rock.obj / rock.mtl      # Nature Kit rock_largeA（OBJ，MTL 纯色）
├── cabin.obj / cabin.mtl    # 旧手写模型（已弃用，可删除）
└── gltf/
    └── cabin/
        ├── cabin.glb                 # City Kit Suburban building-type-a
        └── Textures/colormap.png     # 外部纹理
```

---

## 3. 实施步骤

### 步骤 1：下载模型文件

从 Kenney Assets 下载资源包并解压到 `models/`：
- Nature Kit：https://kenney.nl/assets/nature-kit
- City Kit Suburban：https://kenney.nl/assets/city-kit-suburban

拷贝所选模型到目标目录：
- `models/tree.obj`、`models/tree.mtl` ← `tree_pineDefaultA.*`
- `models/rock.obj`、`models/rock.mtl` ← `rock_largeA.*`
- `models/gltf/cabin/cabin.glb` ← `building-type-a.glb`
- `models/gltf/cabin/Textures/colormap.png` ← City Kit `Textures/colormap.png`

### 步骤 2：修改 CMakeLists.txt

在 tinyobjloader 块之后仅添加 tinygltf（不额外拉取 stb，避免重复定义）：

```cmake
# ---------- tinygltf ----------
FetchContent_Declare(
    tinygltf
    GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG v2.9.3
)
FetchContent_MakeAvailable(tinygltf)
```

在 `target_include_directories` 追加：
```cmake
${tinygltf_SOURCE_DIR}
```

### 步骤 3：扩展 ModelLoader.h

在 `Mesh` 结构中新增材质与纹理字段：

```cpp
struct Mesh {
    unsigned int VAO = 0, VBO = 0;
    unsigned int vertexCount = 0;
    glm::vec3 baseColor = glm::vec3(1.0f);
    unsigned int diffuseMap = 0;
    unsigned int normalMap = 0;
    bool hasDiffuseMap = false;
    bool hasNormalMap = false;
};
```

`Model::loadFromFile` 根据扩展名自动分发 OBJ/GLTF/GLB。

### 步骤 4：重写 ModelLoader.cpp

- 保留现有 OBJ 加载逻辑（提取为 `loadFromOBJ`）。
- 新增 GLTF/GLB 加载：`tinygltf::TinyGLTF` 解析模型 → 读取 POSITION/NORMAL/TEXCOORD_0 → 展开 index buffer → 保持 8-float 顶点格式。
- 新增纹理加载：从 `tinygltf::Image` 读取已解码的像素数据（tinygltf 内部使用 stb_image）。
- 创建默认 1×1 白色/法线纹理，确保无贴图的 mesh 也能安全绑定 sampler。
- `Model::draw` 按 mesh 绑定 diffuseMap（texture unit 0）和 normalMap（texture unit 1）。Kenney 卡通模型通常只有 diffuseMap，normalMap 逻辑保留作为可选项。
- `Model::cleanup` 增加删除 OpenGL 纹理。

### 步骤 5：升级 decoration.fs

新增 uniform：
```glsl
uniform bool hasDiffuseMap;
uniform sampler2D diffuseMap;
uniform bool hasNormalMap;
uniform sampler2D normalMap;
```

修改光照计算：
- 使用 `dFdx`/`dFdy` 在片元着色器中重建 TBN，实现法线贴图（无需顶点切线）。Kenney 卡通模型通常不带 normalMap，此时使用顶点法线。
- 有 diffuseMap 时采样纹理作为 baseColor，并执行 `discard` 处理透明贴图（如树叶）。
- 保留原有 fog、shadow、Phong 光照。

### 步骤 6：修改 main.cpp

替换模型加载路径：
```cpp
Model treeModel, rockModel, cabinModel;
if (!treeModel.loadFromFile(MODEL_DIR "/tree.obj", MODEL_DIR "/")) {
    std::cerr << "Warning: failed to load tree model\n";
}
if (!rockModel.loadFromFile(MODEL_DIR "/rock.obj", MODEL_DIR "/")) {
    std::cerr << "Warning: failed to load rock model\n";
}
if (!cabinModel.loadFromFile(MODEL_DIR "/gltf/cabin/cabin.glb",
                            MODEL_DIR "/gltf/cabin")) {
    std::cerr << "Warning: failed to load GLB cabin model\n";
}
```

调整实例化缩放因子（Kenney 模型尺寸与场景需匹配），先以 0.8~1.2 系数运行观察，再微调。

### 步骤 7：编译与运行验证

- CMake 重新配置并编译。
- 运行 `weather_system.exe`，检查 20 树/30 岩石/5 木屋是否正确加载、卡通纹理是否生效。
- 检查昼夜、雾效、阴影、天气系统是否退化。
- 测试加载失败 fallback：临时重命名模型文件，确认程序仅打印警告不崩溃。

---

## 4. 关键文件

- [CMakeLists.txt](file:///d:/Project/weather/CMakeLists.txt)
- [src/ModelLoader.h](file:///d:/Project/weather/src/ModelLoader.h)
- [src/ModelLoader.cpp](file:///d:/Project/weather/src/ModelLoader.cpp)
- [shaders/decoration.fs](file:///d:/Project/weather/shaders/decoration.fs)
- [src/main.cpp](file:///d:/Project/weather/src/main.cpp)

---

## 5. 风险与回退

| 风险 | 缓解 |
|------|------|
| tinygltf tag 拉取失败 | 改用 `master` 分支或最新 release |
| stb_image 重复定义 | 不单独拉取 stb；在 `ModelLoader.cpp` 中先 `#define STB_IMAGE_IMPLEMENTATION` 再 include `stb_image.h`，并定义 `TINYGLTF_NO_INCLUDE_STB_IMAGE` / `TINYGLTF_NO_STB_IMAGE_WRITE` |
| 法线贴图 Y 方向反向 | 在 `decoration.fs` 中切换 `normal.y = -normal.y`（Kenney 卡通模型通常无 normalMap） |
| 模型尺寸不匹配 | 运行后调整 main.cpp 中 scale 系数 |
| 树叶 alpha 黑边 | `decoration.fs` 中 `if (texColor.a < 0.5) discard` |
| 外部纹理缺失 | 小木屋 GLB 需随附 `Textures/colormap.png`；树/岩石使用 OBJ 纯色材质规避 |
| 加载失败崩溃 | `loadFromFile` 失败仅打印警告，空 mesh 不绘制 |

---

## 6. 验证清单

- [x] tinygltf FetchContent 成功
- [x] 树/岩石 OBJ 与 MTL 正确放置于 `models/`
- [x] 小木屋 GLB 与 `Textures/colormap.png` 正确放置于 `models/gltf/cabin/`
- [x] 编译零错误
- [x] 运行后卡通风格模型可见
- [x] 卡通纹理生效（法线贴图作为可选项）
- [x] 昼夜/雾/阴影/天气系统未退化
- [x] 模型加载失败 fallback 不崩溃
