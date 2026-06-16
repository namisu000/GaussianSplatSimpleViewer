#include "Gaussian.h"
#include <cmath>

void Gaussian::computeCovariance() {
    rotation = normalize(rotation);
    mat3 R = mat3_cast(rotation);

    mat3 S = mat3(
        scale.x, 0, 0,
        0, scale.y, 0,
        0, 0, scale.z
    );

    cov3D = R * S * transpose(R);
}

void Gaussian::clampColorAndOpacity() {
    //color = clamp(color, vec3(0.0f), vec3(1.0f));
    opacity = clamp(opacity, 0.0f, 1.0f);
}

float factorial(int num)
{
    float result = 1;
    for (int i = 1; i <= num; ++i)
    {
        result = result * i;
    }
    return result;
}

float K(int l, int m) {
    float temp = ((2 * l + 1) * factorial(l - abs(m))) / (4.0f * 3.141592f * factorial(l + abs(m)));
    return sqrt(temp);
}

float P(int l, int m, float x)
{
    float pmm = 1.0;
    if (m > 0)
    {
        float somx2 = sqrt((1.0 - x) * (1.0 + x));
        float fact = 1.0;
        for (int i = 1; i <= m; i++)
        {
            pmm *= (-fact) * somx2;
            fact += 2.0;
        }
    }
    if (l == m) return pmm;
    float pmmp1 = x * (2.0 * m + 1.0) * pmm;
    if (l == m + 1) return pmmp1;
    float pll = 0.0;
    for (int ll = m + 2; ll <= l; ++ll)
    {
        pll = ((2.0 * ll - 1.0) * x * pmmp1 - (ll + m - 1.0) * pmm) / (ll - m);
        pmm = pmmp1;
        pmmp1 = pll;
    }
    return pll;
}

float Gaussian::SH(int l, int m, float theta, float phi) const {
    if (m > 0) return sqrt(2.0f) * K(l, m) * cos(m * phi) * P(l, m, cos(theta));
    else if (m < 0) return sqrt(2.0f) * K(l, m) * sin(-m * phi) * P(l, -m, cos(theta));
    else return K(l, 0) * P(l, 0, cos(theta));
}

void Gaussian::getGaussianInfo() {
    cout << "index: " << index << "\n";
    cout << "position: (" << position.x << ", " << position.y << ", " << position.z << ")\n";
    cout << "rotation (quat): (" << rotation.w << ", " << rotation.x << ", " << rotation.y << ", " << rotation.z << ")\n";
    cout << "scale: (" << scale.x << ", " << scale.y << ", " << scale.z << ")\n";
    cout << "color: (" << color.x << ", " << color.y << ", " << color.z << ")\n";
    cout << "opacity: " << opacity << "\n";
    cout << "cov3D matrix:\n";
    for (int row = 0; row < 3; ++row) {
        cout << "  ";
        for (int col = 0; col < 3; ++col) {
            cout << cov3D[col][row] << " ";  // glm은 col-major 이므로 cov3D[col][row]
        }
        cout << "\n";
    }
    cout << "--------------------------------------\n";
}

vec3 Gaussian::evalSHColor(const vec3& dir) const
{
    if (!hasSH) {
        // SH 없으면 기존 색 리턴(혹은 vec3(0))
        return color;
    }

    vec3 n = normalize(dir);
    // θ = arccos(z), φ = atan2(y,x) (표준 구면좌표)
    float theta = acos(clamp(n.z, -1.0f, 1.0f));
    float phi = atan2(n.y, n.x); // [-pi,pi]

    // 9개 기저 한 번에 구해 합성
    float Y[9];
    for (int i = 0; i < 9; ++i) {
        int l, m; idxToLM(i, l, m);
        Y[i] = SH(l, m, theta, phi);
    }

    float r = 0.f, g = 0.f, b = 0.f;
    for (int i = 0; i < 9; ++i) {
        r += shR[i] * Y[i];
        g += shG[i] * Y[i];
        b += shB[i] * Y[i];
    }

    // 필요하면 클램프(학습/정규화 상태에 따라)
    // r = clamp(r, 0.f, 1.f); g = clamp(g, 0.f, 1.f); b = clamp(b, 0.f, 1.f);
    return vec3(r, g, b);
}