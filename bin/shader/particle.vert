#version 460

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aColor;
layout (location = 2) in float aSize;

uniform mat4 view;
uniform mat4 projection;

out vec4 vColor;

void main()
{
    vec4 viewPos = view * vec4(aPos, 1.0);
    gl_Position = projection * viewPos;

    float dist = length(viewPos.xyz);
    gl_PointSize = aSize * (300.0 / dist);

    gl_PointSize = clamp(gl_PointSize, 1.0, 128.0);
    
    vColor = aColor;
}
