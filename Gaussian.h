#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm.hpp>
#include <gtx/quaternion.hpp>
#include <gtc/matrix_transform.hpp>
#include <iostream>
#include <array>
#include <vector>

using namespace std;
using namespace glm;

class Gaussian
{
public:
    int index;
    vec3 position;
    quat rotation;
    vec3 scale;
    vec3 color;
    float opacity;
    mat3 cov3D;
    array<float, 9> shR;
    array<float, 9> shG;
    array<float, 9> shB;
    bool hasSH = false;

    inline void setIndex(int index) { this->index = index; }
    inline void setPosition(vec3 position) { this->position = position; }
    inline void setRotation(quat rotation) { this->rotation = rotation; }
    inline void setScale(vec3 scale) { this->scale = exp(scale); }
    inline void setColor(vec3 color) { this->color = color; }
    inline void setOpacity(float opacity) { this->opacity = exp(opacity); }
    void setSH_L2(const array<float, 9>& r, const array<float, 9>& g, const array<float, 9>& b) { shR = r; shG = g; shB = b; }

    inline vec3 getPosition() { return position; }
    inline quat getRotation() { return rotation; }
    inline vec3 getScale() { return scale; }
    inline void packSH_toSoA(std::vector<float>& outR,
        std::vector<float>& outG,
        std::vector<float>& outB) const
    {
        outR.insert(outR.end(), shR.begin(), shR.end());
        outG.insert(outG.end(), shG.begin(), shG.end());
        outB.insert(outB.end(), shB.begin(), shB.end());
    }

    void computeCovariance();
    void clampColorAndOpacity();
    void getGaussianInfo();
    float SH(int l, int m, float theta, float phi) const;
    vec3 evalSHColor(const vec3& dir) const;

private:
    static inline void idxToLM(int i, int& l, int& m)
    {
        static const int L[9] = { 0,1,1,1,2,2,2,2,2 };
        static const int M[9] = { 0,-1,0,1,-2,-1,0,1,2 };
        l = L[i]; m = M[i];
    }
};

