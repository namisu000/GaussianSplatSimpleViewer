#version 330 core
in vec2 texCoord;
in vec3 fColor;
in float fOpacity;

uniform float scaleFactor;
uniform sampler2D gaussianTexture;

out vec4 FragColor;

float K_l0(int l) {
    return sqrt((2.0f * l + 1.0f) / (4.0f * 3.141592f));
}

const float PI = 3.141592f;
const float maxR2 = 0; // 0.5°¡ Áß½É -> 0.5 - 0.5 = 0 -> maxR2 = 0;      
float sigma = 0.2f;

float G(vec2 tex) {
    vec2 centered = tex - vec2(0.5);
    float sigma2 = sigma * sigma;
    float r2 = dot(centered, centered);
    float maxG = exp(-maxR2 / (2.0f * sigma2)) / (2.0 * PI * sigma2);
    float g = exp(-r2 / (2.0f * sigma2)) / (2.0 * PI * sigma2);
    return g / maxG;
}
void main() {
    float a = G(texCoord); 
    float alpha = a * fOpacity;
    vec3 shColor = 0.5 + fColor * K_l0(0);
    shColor = max(shColor, vec3(0.0));

    if (alpha < 0.03f)
        discard;

    FragColor = vec4(shColor, alpha);
}
