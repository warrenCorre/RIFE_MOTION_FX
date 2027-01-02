#include "check.h"
#include "core/argb.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace rmfx;

template <class T>
static void testDepth(ArgbDepth depth, T white) {
    // 3x2 with four unused values per row.
    const int stride = 3 * 4 + 4;
    std::vector<T> pixels(stride * 2, static_cast<T>(7));
    for (int i = 0; i < 3 * 2; ++i) {
        T* p = &pixels[(i / 3) * stride + (i % 3) * 4];
        p[0] = white;
        p[1] = i == 4 ? white : static_cast<T>(0);
        p[2] = static_cast<T>(0);
        p[3] = i == 0 ? white : static_cast<T>(0);
    }
    const int rowBytes = stride * static_cast<int>(sizeof(T));
    const ArgbImage image = {pixels.data(), rowBytes, 3, 2, 10, 20, depth};
    float rgba[24];
    argbToRgba(image, rgba);
    CHECK(rgba[0] == 0 && rgba[2] == 1 && rgba[3] == 1);          // first pixel is blue
    CHECK(rgba[4 * 4] == 1 && rgba[4 * 4 + 2] == 0);              // second row, middle is red

    // The target begins one pixel to the right and ends one below.
    std::vector<T> copy(stride * 2, static_cast<T>(7));
    const ArgbImage target = {copy.data(), rowBytes, 3, 2, 11, 21, depth};
    copyArgb(image, target);
    CHECK(copy[0] == white && copy[1] == white);                  // the red pixel moved to the corner
    CHECK(copy[8] == 0 && copy[stride] == 0);                     // nothing there
    CHECK(copy[12] == static_cast<T>(7));                         // the gap after a row stays untouched

    fillArgb(target, 12, 0, 100, 22, true);
    CHECK(copy[1] == white && copy[2] == 0 && copy[4] == white && copy[5] == white && copy[11] == white);
    CHECK(copy[12] == static_cast<T>(7) && copy[stride + 4] == 0);
}

int main() {
    testDepth<std::uint8_t>(ArgbDepth::k8, 255);
    testDepth<std::uint16_t>(ArgbDepth::k16, 32768);
    testDepth<float>(ArgbDepth::kFloat, 1.0f);
    return g_failures != 0;
}
