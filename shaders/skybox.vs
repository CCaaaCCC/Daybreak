#version 330 core
layout (location = 0) in vec3 aPos;

out vec3 LocalPos;

uniform mat4 view;
uniform mat4 projection;

void main()
{
    LocalPos = aPos;
    // 移除视图矩阵的平移，使天空盒始终包围相机
    mat4 viewNoTranslate = mat4(mat3(view));
    vec4 clipPos = projection * viewNoTranslate * vec4(aPos, 1.0);
    // 设置 z = w 使深度为 1.0（远平面），配合 GL_LEQUAL 深度测试
    gl_Position = clipPos.xyww;
}
