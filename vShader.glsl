#version 330 core
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 covRow0;
layout(location = 2) in vec3 covRow1;
layout(location = 3) in vec3 covRow2;
layout(location = 4) in vec3 inColor;
layout(location = 5) in float inOpacity;

out vec3 vPosition;
out mat3 vCov;
out vec3 vColor;
out float vOpacity;

void main() {
    vPosition = inPosition;
    vCov = mat3(covRow0, covRow1, covRow2);
    vColor = inColor;
    vOpacity = inOpacity;
}
