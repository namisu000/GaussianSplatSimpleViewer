#include "ellipse.h"
#include <opencv2/opencv.hpp>
#include <cmath>
#include <stdio.h>

int createElipse() {
    const int texSize = 256; // 256x256 텍스처
    cv::Mat alpha(texSize, texSize, CV_8UC1);

    float center = texSize / 2.0f;
    float radius = texSize / 2.0f;

    for (int y = 0; y < texSize; ++y) {
        for (int x = 0; x < texSize; ++x) {
            float dx = (x - center) / radius;
            float dy = (y - center) / radius;
            float r2 = dx * dx + dy * dy;

            // 가우시안 모양 알파: 중심은 255, 바깥은 0
            float alphaVal = std::exp(-r2 * 4.0f) * 255.0f;
            alpha.at<uchar>(y, x) = static_cast<uchar>(alphaVal);
        }
    }

    cv::imwrite("c:\\GS\\temp\\ellipse_alpha.png", alpha);
    return 0;
}
