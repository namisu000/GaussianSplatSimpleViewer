#pragma once
#define GLM_FORCE_PURE 
#include <string>
#include <vector>
#include <array>
#include <glm.hpp>

#include "tinyply.h"
#include "example-utils.hpp"

using namespace std;
using namespace glm;
using namespace tinyply;

class ReadPlyFile {
public:
	static shared_ptr<PlyData> vertices, normals, colors, scales, rotations, opacity;
	
	static int ObjectVertCount;
	static vector<vec3> position;
	static vector<vec3> color;
	static vector<array<float, 9>> r9;
	static vector<array<float, 9>> g9;
	static vector<array<float, 9>> b9;
	static vector<vec3> scale;
	static vector<vec4>rotation;
	static vector<float> op;
	static shared_ptr<PlyData> sh_rest;

	static void read_ply_file(const string& filepath, const bool preload_into_memory);
	static inline void fill_L2_from_rest_blocked(
		const float* rest_i,
		array<float, 9>& outR,
		array<float, 9>& outG,
		array<float, 9>& outB,
		const glm::vec3& dc
	) {
		outR[0] = dc.r; outG[0] = dc.g; outB[0] = dc.b;

		// R block (0..14) ¡æ ¾Õ 8°³
		for (int k = 0; k < 8; ++k) outR[1 + k] = rest_i[0 + k];
		// G block (15..29)
		for (int k = 0; k < 8; ++k) outG[1 + k] = rest_i[8 + k];
		// B block (30..44)
		for (int k = 0; k < 8; ++k) outB[1 + k] = rest_i[16 + k];
	}
};