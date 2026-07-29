#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aColor;
layout (location = 2) in float aType;

out vec4 Color;
out float Type;

uniform mat4 view;
uniform mat4 projection;

void main()
{
    Color = aColor;
    Type = aType;

    gl_Position = projection * view * vec4(aPos, 1.0);

    // 按粒子类型设置点大小
    if (aType < 0.5)
        gl_PointSize = 6.0;   // 雨：细长条
    else if (aType < 1.5)
        gl_PointSize = 12.0;  // 雪：圆润软雪花
    else
        gl_PointSize = 4.0;   // 飞溅：微小水滴
}
