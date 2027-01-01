#include "check.h"
#include "paint_code.h"

#include <vector>

namespace {

constexpr int kWidth = 160, kHeight = 90;
constexpr int kRowBytes = kWidth * rmfx::kChannels * static_cast<int>(sizeof(float));
constexpr rmfx::Rect kBounds{0, 0, kWidth, kHeight};

std::vector<float> coded(int code) {
    std::vector<float> pixels(static_cast<size_t>(kWidth) * kHeight * rmfx::kChannels, 0.25f);
    paintFrameCode({pixels.data(), kRowBytes, kBounds}, code);
    return pixels;
}
int read(const std::vector<float>& pixels) { return rmfx::readFrameCode({pixels.data(), kRowBytes, kBounds}); }

void readsEveryNumber() {
    for (int code = 0; code < 1024; ++code) CHECK(read(coded(code)) == code);
}

void readsDimmedAndOffsetPictures() {
    std::vector<float> pixels = coded(300);
    for (float& v : pixels) v = v * 0.5f + 0.05f;
    CHECK(read(pixels) == 300);
    CHECK(rmfx::readFrameCode({pixels.data(), kRowBytes, {-80, 10, 80, 100}}) == 300);
}

void readsNegativeRowBytes() {
    const std::vector<float> pixels = coded(77);
    std::vector<float> flipped(pixels.size());
    const size_t row = static_cast<size_t>(kWidth) * rmfx::kChannels;
    for (size_t y = 0; y < kHeight; ++y) {
        for (size_t x = 0; x < row; ++x) flipped[(kHeight - 1 - y) * row + x] = pixels[y * row + x];
    }
    CHECK(rmfx::readFrameCode({flipped.data() + (kHeight - 1) * row, -kRowBytes, kBounds}) == 77);
    CHECK(read(flipped) == rmfx::kNoCode);  // upside down
}

void recognisesBlends() {
    const std::vector<float> a = coded(10), b = coded(11);
    std::vector<float> mix(a.size());
    for (size_t i = 0; i < a.size(); ++i) mix[i] = 0.5f * (a[i] + b[i]);
    CHECK(read(mix) == rmfx::kBlendedCode);
}

void rejectsOtherPictures() {
    const std::vector<float> flat(coded(0).size(), 0.5f);
    CHECK(read(flat) == rmfx::kNoCode);
    CHECK(rmfx::readFrameCode({flat.data(), 80, {0, 0, 5, 3}}) == rmfx::kNoCode);
    CHECK(rmfx::readFrameCode({nullptr, kRowBytes, kBounds}) == rmfx::kNoCode);
}

void signatureFollowsThePixels() {
    const std::vector<float> a = coded(5), b = coded(6);
    const auto signature = [](const std::vector<float>& p) { return rmfx::imageSignature({p.data(), kRowBytes, kBounds}); };
    CHECK(signature(a) == signature(coded(5)));
    CHECK(signature(a) != signature(b));
}

}  // namespace

int main() {
    readsEveryNumber();
    readsDimmedAndOffsetPictures();
    readsNegativeRowBytes();
    recognisesBlends();
    rejectsOtherPictures();
    signatureFollowsThePixels();
    std::printf("frame code: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
