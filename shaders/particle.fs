#version 330 core
out vec4 FragColor;

in vec4 Color;
in float Type;

void main()
{
    // gl_PointCoord 在点精灵内位于 [0,1]^2 范围
    vec2 coord = gl_PointCoord - vec2(0.5);

    if (Type < 0.5)
    {
        // 雨：渲染为点顶部附近的细小竖直条纹
        if (gl_PointCoord.y < 0.3)
            FragColor = vec4(Color.rgb, Color.a);
        else
            discard;
    }
    else if (Type < 1.5)
    {
        // 雪：圆形柔软雪花
        float dist = length(coord);
        if (dist > 0.5)
            discard;
        float alpha = 1.0 - smoothstep(0.3, 0.5, dist);
        FragColor = vec4(Color.rgb, Color.a * alpha);
    }
    else
    {
        // 飞溅：微小圆形水滴
        float dist = length(coord);
        if (dist > 0.5)
            discard;
        float alpha = 1.0 - smoothstep(0.3, 0.5, dist);
        FragColor = vec4(Color.rgb, Color.a * alpha);
    }
}
