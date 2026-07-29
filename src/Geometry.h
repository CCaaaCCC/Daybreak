#ifndef GEOMETRY_H
#define GEOMETRY_H

#include <vector>
#include <cmath>
#include <glm/glm.hpp>

// 生成圆柱体（用于树干）
inline void generateCylinder(std::vector<float>& vertices, float radius, float height, int segments) {
    float segmentAngle = 2.0f * 3.14159f / segments;
    
    for (int i = 0; i < segments; i++) {
        float angle1 = i * segmentAngle;
        float angle2 = (i + 1) * segmentAngle;
        
        float x1 = cos(angle1) * radius;
        float z1 = sin(angle1) * radius;
        float x2 = cos(angle2) * radius;
        float z2 = sin(angle2) * radius;
        
        // 底部三角形
        vertices.push_back(0.0f); vertices.push_back(0.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        // 顶部三角形
        vertices.push_back(0.0f); vertices.push_back(height); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(height); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x1); vertices.push_back(height); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        // 侧面三角形1
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(height); vertices.push_back(z2);
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        // 侧面三角形2
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(height); vertices.push_back(z2);
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x1); vertices.push_back(height); vertices.push_back(z1);
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
    }
}

// 生成圆锥体（用于树冠）
inline void generateCone(std::vector<float>& vertices, float radius, float height, int segments) {
    float segmentAngle = 2.0f * 3.14159f / segments;
    
    for (int i = 0; i < segments; i++) {
        float angle1 = i * segmentAngle;
        float angle2 = (i + 1) * segmentAngle;
        
        float x1 = cos(angle1) * radius;
        float z1 = sin(angle1) * radius;
        float x2 = cos(angle2) * radius;
        float z2 = sin(angle2) * radius;
        
        // 底部三角形
        vertices.push_back(0.0f); vertices.push_back(0.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(0.0f); vertices.push_back(-1.0f); vertices.push_back(0.0f);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        // 侧面三角形
        vertices.push_back(0.0f); vertices.push_back(height); vertices.push_back(0.0f);
        glm::vec3 n1 = glm::normalize(glm::vec3(x1, radius, z1));
        vertices.push_back(n1.x); vertices.push_back(n1.y); vertices.push_back(n1.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
        vertices.push_back(n1.x); vertices.push_back(n1.y); vertices.push_back(n1.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(x2); vertices.push_back(0.0f); vertices.push_back(z2);
        glm::vec3 n2 = glm::normalize(glm::vec3(x2, radius, z2));
        vertices.push_back(n2.x); vertices.push_back(n2.y); vertices.push_back(n2.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
    }
}

// 生成低多边形球体（用于岩石）
inline void generateIcosphere(std::vector<float>& vertices, float radius, int subdivisions) {
    // 简化的icosphere生成
    float t = (1.0f + sqrt(5.0f)) / 2.0f;
    
    std::vector<glm::vec3> vertices_ico = {
        {-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0},
        {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t},
        {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}
    };
    
    // 归一化
    for (auto& v : vertices_ico) {
        v = glm::normalize(v);
    }
    
    std::vector<int> indices = {
        0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11,
        1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8,
        3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9,
        4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1
    };
    
    // 生成三角形
    for (size_t i = 0; i < indices.size(); i += 3) {
        glm::vec3 v0 = vertices_ico[indices[i]] * radius;
        glm::vec3 v1 = vertices_ico[indices[i+1]] * radius;
        glm::vec3 v2 = vertices_ico[indices[i+2]] * radius;
        
        glm::vec3 normal = glm::normalize(glm::cross(v1 - v0, v2 - v0));
        
        // 三角形1
        vertices.push_back(v0.x); vertices.push_back(v0.y); vertices.push_back(v0.z);
        vertices.push_back(normal.x); vertices.push_back(normal.y); vertices.push_back(normal.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(v1.x); vertices.push_back(v1.y); vertices.push_back(v1.z);
        vertices.push_back(normal.x); vertices.push_back(normal.y); vertices.push_back(normal.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
        
        vertices.push_back(v2.x); vertices.push_back(v2.y); vertices.push_back(v2.z);
        vertices.push_back(normal.x); vertices.push_back(normal.y); vertices.push_back(normal.z);
        vertices.push_back(0.0f); vertices.push_back(0.0f);
    }
}

#endif // GEOMETRY_H
