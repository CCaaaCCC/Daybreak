#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

// tinygltf 源码目录已包含 stb_image.h；先在此 TU 中生成实现，
// 再禁止 tinygltf 重复包含 stb_image.h，避免实现段被处理两次。
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_IMPLEMENTATION
#include "tiny_gltf.h"

#include "ModelLoader.h"
#include "Shader.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>

// -----------------------------------------------------------------------------
// 默认 1x1 纹理（白色漫反射 / 中性法线），避免无贴图 mesh 的 sampler 未定义行为
// -----------------------------------------------------------------------------
static unsigned int defaultWhiteTexture = 0;
static unsigned int defaultNormalTexture = 0;

static unsigned int create1x1Texture(const glm::vec3& color)
{
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char data[4] = {
        static_cast<unsigned char>(glm::clamp(color.r, 0.0f, 1.0f) * 255.0f),
        static_cast<unsigned char>(glm::clamp(color.g, 0.0f, 1.0f) * 255.0f),
        static_cast<unsigned char>(glm::clamp(color.b, 0.0f, 1.0f) * 255.0f),
        255
    };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}

static void ensureDefaultTextures()
{
    if (!defaultWhiteTexture)  defaultWhiteTexture  = create1x1Texture(glm::vec3(1.0f));
    if (!defaultNormalTexture) defaultNormalTexture = create1x1Texture(glm::vec3(0.5f, 0.5f, 1.0f));
}

// -----------------------------------------------------------------------------
// 通用 VAO 创建：8-float 顶点格式 [pos(3) + normal(3) + texcoord(2)]
// -----------------------------------------------------------------------------
static void createMeshVAO(Mesh& mesh, const std::vector<float>& verts)
{
    mesh.vertexCount = static_cast<unsigned int>(verts.size() / 8);
    if (mesh.vertexCount == 0) return;

    glGenVertexArrays(1, &mesh.VAO);
    glGenBuffers(1, &mesh.VBO);
    glBindVertexArray(mesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));

    glBindVertexArray(0);
}

// -----------------------------------------------------------------------------
// OBJ 加载（原有逻辑）
// -----------------------------------------------------------------------------
static bool loadFromOBJ(Model& model, const std::string& objPath, const std::string& mtlBaseDir)
{
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    bool ret = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
                                objPath.c_str(), mtlBaseDir.c_str(), true);
    if (!warn.empty()) std::cerr << "tinyobj warning: " << warn << "\n";
    if (!err.empty())  std::cerr << "tinyobj error: " << err << "\n";
    if (!ret) return false;

    std::map<int, std::vector<float>> buckets;

    for (const auto& shape : shapes)
    {
        size_t indexOffset = 0;
        for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f)
        {
            int faceVerts = shape.mesh.num_face_vertices[f];
            int matId = shape.mesh.material_ids[f];
            if (matId < 0) matId = 0;
            auto& verts = buckets[matId];

            for (int v = 0; v < faceVerts; ++v)
            {
                const tinyobj::index_t& idx = shape.mesh.indices[indexOffset + v];
                float px = 0, py = 0, pz = 0;
                if (idx.vertex_index >= 0) {
                    px = attrib.vertices[3 * idx.vertex_index + 0];
                    py = attrib.vertices[3 * idx.vertex_index + 1];
                    pz = attrib.vertices[3 * idx.vertex_index + 2];
                }
                float nx = 0, ny = 0, nz = 0;
                if (idx.normal_index >= 0) {
                    nx = attrib.normals[3 * idx.normal_index + 0];
                    ny = attrib.normals[3 * idx.normal_index + 1];
                    nz = attrib.normals[3 * idx.normal_index + 2];
                }
                float tu = 0, tv = 0;
                if (idx.texcoord_index >= 0) {
                    tu = attrib.texcoords[2 * idx.texcoord_index + 0];
                    tv = attrib.texcoords[2 * idx.texcoord_index + 1];
                }
                verts.push_back(px); verts.push_back(py); verts.push_back(pz);
                verts.push_back(nx); verts.push_back(ny); verts.push_back(nz);
                verts.push_back(tu); verts.push_back(tv);
            }
            indexOffset += faceVerts;
        }
    }

    for (const auto& [matId, verts] : buckets)
    {
        Mesh mesh;
        if (matId >= 0 && matId < (int)materials.size()) {
            mesh.baseColor = glm::vec3(materials[matId].diffuse[0],
                                       materials[matId].diffuse[1],
                                       materials[matId].diffuse[2]);
        }
        createMeshVAO(mesh, verts);
        if (mesh.vertexCount > 0) model.meshes.push_back(mesh);
    }

    return !model.meshes.empty();
}

// -----------------------------------------------------------------------------
// 纹理加载（GLTF）
// -----------------------------------------------------------------------------
static unsigned int loadTextureFromImage(const tinygltf::Image& image, const std::string& baseDir)
{
    ensureDefaultTextures();

    const unsigned char* data = nullptr;
    int width = 0, height = 0, channels = 0;

    if (!image.image.empty()) {
        // tinygltf 已加载内嵌或外部图片（内部使用 stb_image 解码）
        data = image.image.data();
        width = image.width;
        height = image.height;
        channels = image.component;
    } else {
        std::cerr << "tinygltf did not decode image: " << image.uri << "\n";
        return 0;
    }

    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);

    GLenum internalFormat = (channels == 4) ? GL_RGBA : GL_RGB;
    GLenum format = internalFormat;
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format,
                 GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    return tex;
}

// -----------------------------------------------------------------------------
// GLTF/GLB 网格加载
// -----------------------------------------------------------------------------
static void readGLTFAttribute(const tinygltf::Model& model, const tinygltf::Accessor& acc,
                              const unsigned char*& outPtr, int& outStride, int& outCount)
{
    const tinygltf::BufferView& bv = model.bufferViews[acc.bufferView];
    const tinygltf::Buffer& buf = model.buffers[bv.buffer];
    outPtr = buf.data.data() + bv.byteOffset + acc.byteOffset;
    outStride = acc.ByteStride(bv);
    if (outStride == 0) {
        outStride = tinygltf::GetComponentSizeInBytes(acc.componentType) *
                    tinygltf::GetNumComponentsInType(acc.type);
    }
    outCount = static_cast<int>(acc.count);
}

static bool loadGLTFMesh(Mesh& mesh, const tinygltf::Model& model,
                         const tinygltf::Mesh& gltfMesh,
                         const std::string& baseDir)
{
    std::vector<float> verts;

    for (const auto& prim : gltfMesh.primitives)
    {
        if (prim.mode != TINYGLTF_MODE_TRIANGLES) continue;

        auto posIt = prim.attributes.find("POSITION");
        if (posIt == prim.attributes.end()) continue;

        const tinygltf::Accessor& posAcc = model.accessors[posIt->second];
        const unsigned char* posPtr = nullptr; int posStride = 0, posCount = 0;
        readGLTFAttribute(model, posAcc, posPtr, posStride, posCount);

        const unsigned char* normPtr = nullptr; int normStride = 0;
        auto normIt = prim.attributes.find("NORMAL");
        if (normIt != prim.attributes.end()) {
            const tinygltf::Accessor& acc = model.accessors[normIt->second];
            int count = 0;
            readGLTFAttribute(model, acc, normPtr, normStride, count);
        }

        const unsigned char* uvPtr = nullptr; int uvStride = 0;
        auto uvIt = prim.attributes.find("TEXCOORD_0");
        if (uvIt != prim.attributes.end()) {
            const tinygltf::Accessor& acc = model.accessors[uvIt->second];
            int count = 0;
            readGLTFAttribute(model, acc, uvPtr, uvStride, count);
        }

        auto pushVertex = [&](size_t idx) {
            glm::vec3 p = *reinterpret_cast<const glm::vec3*>(posPtr + idx * posStride);
            glm::vec3 n = normPtr ? *reinterpret_cast<const glm::vec3*>(normPtr + idx * normStride)
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
            glm::vec2 uv = uvPtr ? *reinterpret_cast<const glm::vec2*>(uvPtr + idx * uvStride)
                                 : glm::vec2(0.0f);

            verts.push_back(p.x); verts.push_back(p.y); verts.push_back(p.z);
            verts.push_back(n.x); verts.push_back(n.y); verts.push_back(n.z);
            verts.push_back(uv.x); verts.push_back(uv.y);
        };

        if (prim.indices >= 0) {
            const tinygltf::Accessor& idxAcc = model.accessors[prim.indices];
            const tinygltf::BufferView& idxBv = model.bufferViews[idxAcc.bufferView];
            const tinygltf::Buffer& idxBuf = model.buffers[idxBv.buffer];
            const unsigned char* idxPtr = idxBuf.data.data() + idxBv.byteOffset + idxAcc.byteOffset;
            int idxStride = idxAcc.ByteStride(idxBv);
            if (idxStride == 0) {
                idxStride = tinygltf::GetComponentSizeInBytes(idxAcc.componentType);
            }

            size_t triCount = idxAcc.count / 3;
            for (size_t t = 0; t < triCount; ++t) {
                for (int k = 0; k < 3; ++k) {
                    size_t offset = (t * 3 + k) * idxStride;
                    size_t idx = 0;
                    if (idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT) {
                        idx = *reinterpret_cast<const unsigned int*>(idxPtr + offset);
                    } else if (idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
                        idx = *reinterpret_cast<const unsigned short*>(idxPtr + offset);
                    } else if (idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
                        idx = *reinterpret_cast<const unsigned char*>(idxPtr + offset);
                    }
                    pushVertex(idx);
                }
            }
        } else {
            for (size_t i = 0; i < posAcc.count; i += 3) {
                pushVertex(i); pushVertex(i + 1); pushVertex(i + 2);
            }
        }

        // 读取材质（每个 primitive 一个材质）
        if (prim.material >= 0 && prim.material < (int)model.materials.size()) {
            const tinygltf::Material& mat = model.materials[prim.material];
            mesh.baseColor = glm::vec3(
                static_cast<float>(mat.pbrMetallicRoughness.baseColorFactor[0]),
                static_cast<float>(mat.pbrMetallicRoughness.baseColorFactor[1]),
                static_cast<float>(mat.pbrMetallicRoughness.baseColorFactor[2]));

            if (mat.pbrMetallicRoughness.baseColorTexture.index >= 0) {
                int texIdx = mat.pbrMetallicRoughness.baseColorTexture.index;
                int imgIdx = model.textures[texIdx].source;
                if (imgIdx >= 0 && imgIdx < (int)model.images.size()) {
                    mesh.diffuseMap = loadTextureFromImage(model.images[imgIdx], baseDir);
                    mesh.hasDiffuseMap = (mesh.diffuseMap != 0);
                }
            }
            if (mat.normalTexture.index >= 0) {
                int texIdx = mat.normalTexture.index;
                int imgIdx = model.textures[texIdx].source;
                if (imgIdx >= 0 && imgIdx < (int)model.images.size()) {
                    mesh.normalMap = loadTextureFromImage(model.images[imgIdx], baseDir);
                    mesh.hasNormalMap = (mesh.normalMap != 0);
                }
            }
        }
    }

    createMeshVAO(mesh, verts);
    return mesh.vertexCount > 0;
}

static bool loadFromGLTF(Model& model, const std::string& path, const std::string& baseDir)
{
    tinygltf::TinyGLTF loader;
    tinygltf::Model gltfModel;
    std::string err, warn;

    bool ret = false;
    if (path.size() > 4 && path.substr(path.size() - 4) == ".glb") {
        ret = loader.LoadBinaryFromFile(&gltfModel, &err, &warn, path);
    } else {
        ret = loader.LoadASCIIFromFile(&gltfModel, &err, &warn, path);
    }

    if (!warn.empty()) std::cerr << "tinygltf warning: " << warn << "\n";
    if (!err.empty())  std::cerr << "tinygltf error: " << err << "\n";
    if (!ret) return false;

    for (const auto& gltfMesh : gltfModel.meshes) {
        Mesh mesh;
        if (loadGLTFMesh(mesh, gltfModel, gltfMesh, baseDir)) {
            model.meshes.push_back(mesh);
        }
    }

    return !model.meshes.empty();
}

// -----------------------------------------------------------------------------
// Model 公共接口
// -----------------------------------------------------------------------------
bool Model::loadFromFile(const std::string& path, const std::string& baseDir)
{
    std::string ext = path.substr(path.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (ext == "obj") {
        return loadFromOBJ(*this, path, baseDir);
    }
    if (ext == "gltf" || ext == "glb") {
        return loadFromGLTF(*this, path, baseDir);
    }

    std::cerr << "Unsupported model format: " << ext << "\n";
    return false;
}

void Model::draw(const Shader& shader, const glm::mat4& model) const
{
    shader.setMat4("model", model);
    for (const auto& mesh : meshes)
    {
        shader.setVec3("objectColor", mesh.baseColor);
        shader.setBool("hasDiffuseMap", mesh.hasDiffuseMap);
        shader.setBool("hasNormalMap", mesh.hasNormalMap);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mesh.hasDiffuseMap ? mesh.diffuseMap : defaultWhiteTexture);
        shader.setInt("diffuseMap", 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, mesh.hasNormalMap ? mesh.normalMap : defaultNormalTexture);
        shader.setInt("normalMap", 1);

        glBindVertexArray(mesh.VAO);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
    }
    glBindVertexArray(0);
}

void Model::drawShadow(const Shader& shader, const glm::mat4& model) const
{
    shader.setMat4("model", model);
    for (const auto& mesh : meshes)
    {
        glBindVertexArray(mesh.VAO);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
    }
    glBindVertexArray(0);
}

void Model::cleanup()
{
    for (auto& mesh : meshes)
    {
        if (mesh.VAO) glDeleteVertexArrays(1, &mesh.VAO);
        if (mesh.VBO) glDeleteBuffers(1, &mesh.VBO);
        if (mesh.diffuseMap) glDeleteTextures(1, &mesh.diffuseMap);
        if (mesh.normalMap) glDeleteTextures(1, &mesh.normalMap);
    }
    meshes.clear();
}
