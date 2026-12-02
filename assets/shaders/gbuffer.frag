#version 410 core
in vec3 vViewNormal;
in float vDepth;
out vec4 FragColor;

void main() {
    vec3 n = normalize(vViewNormal);
    if (!gl_FrontFacing) n = -n;
    FragColor = vec4(n, vDepth);
}
