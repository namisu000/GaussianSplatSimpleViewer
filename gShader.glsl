#version 330 core
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;

uniform mat4 view;
uniform mat4 projection;
uniform float scaleFactor;
uniform bool setBillboarding;
uniform vec3 cameraPosition;

in vec3 vPosition[];
in mat3 vCov[];
in vec3 vColor[];
in float vOpacity[];

out vec2 texCoord;
out vec3 fColor;
out float fOpacity;
out mat3 fCov;

void main() {
    mat4 VP = projection * view;

    vec3 camRight = vec3(view[0][0], view[0][1], view[0][2]);
    vec3 camUp = vec3(view[1][0], view[1][1], view[1][2]);
    vec3 camForward = vec3(view[2][0], view[2][1], view[2][2]);

    mat3 C = mat3(camRight, camUp, camForward);

    vec3 BillBoardNormal = normalize(cameraPosition - vPosition[0]); //≥Î∏ª∫§≈Õ
    vec3 BillBoardRight = normalize(cross(BillBoardNormal, camUp));
    vec3 BillBoardUp = normalize(cross(BillBoardRight, BillBoardNormal));
   
    mat3 B = mat3(BillBoardRight, BillBoardUp, BillBoardNormal);

    mat3 vCov_B = transpose(B) * vCov[0] * B;

    vec3 center = vPosition[0];

    float quadSize = 1.0;

    vec3 quad[4] = vec3[](
        vec3(-quadSize, -quadSize, 0.0f),
        vec3(quadSize, -quadSize, 0.0f),
        vec3(-quadSize, quadSize, 0.0f),
        vec3(quadSize, quadSize, 0.0f)
        );
   

    for (int i = 0; i < 4; ++i) {
        vec3 transformed = vCov_B * quad[i];
        vec3 finalPos = center + BillBoardRight * transformed.x * scaleFactor + BillBoardUp * transformed.y * scaleFactor;
        gl_Position = VP * vec4(finalPos, 1.0);
        texCoord = (quad[i].xy + vec2(1.0)) * 0.5;
        fColor = vColor[0];
        fOpacity = vOpacity[0];
        fCov = vCov[0];
        EmitVertex();
    }

    EndPrimitive();
}
