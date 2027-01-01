#include "image_scaler.hpp"

#include <catch2/catch.hpp>

namespace msrv {
namespace image_scaler_tests {

// 24-bit BMP, left half is black and right half has specified brightness
std::vector<uint8_t> makeBitmap(uint32_t width, uint32_t height, uint8_t brightness)
{
    constexpr uint32_t HEADER_SIZE = 54;

    auto stride = (width * 3 + 3) & ~3u;
    std::vector<uint8_t> result(HEADER_SIZE + static_cast<size_t>(stride) * height);

    auto put = [&](size_t offset, uint32_t value, int bytes) {
        for (int i = 0; i < bytes; i++)
            result[offset + i] = static_cast<uint8_t>(value >> (8 * i));
    };

    put(0, 0x4D42, 2);
    put(2, static_cast<uint32_t>(result.size()), 4);
    put(10, HEADER_SIZE, 4);
    put(14, 40, 4);
    put(18, width, 4);
    put(22, height, 4);
    put(26, 1, 2);
    put(28, 24, 2);
    put(34, stride * height, 4);

    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = width / 2 * 3; x < width * 3; x++)
            result[HEADER_SIZE + static_cast<size_t>(y) * stride + x] = brightness;

    return result;
}

#ifdef MSRV_OS_WINDOWS

// Reads size from the start of frame segment
std::pair<int, int> getJpegSize(const std::vector<uint8_t>& data)
{
    REQUIRE(data.size() > 4);
    REQUIRE(data[0] == 0xFF);
    REQUIRE(data[1] == 0xD8);

    for (size_t i = 2; i + 9 < data.size() && data[i] == 0xFF;)
    {
        if (data[i + 1] == 0xC0 || data[i + 1] == 0xC2)
            return {data[i + 7] * 256 + data[i + 8], data[i + 5] * 256 + data[i + 6]};

        i += 2 + data[i + 2] * 256 + data[i + 3];
    }

    return {0, 0};
}

TEST_CASE("scale image")
{
    auto scaled = scaleImage(makeBitmap(1200, 800, 200), 100);
    REQUIRE(scaled.status == ScaleStatus::SCALED);
    REQUIRE(getJpegSize(scaled.data) == std::make_pair(150, 100));

    scaled = scaleImage(makeBitmap(50, 60, 200), 100);
    REQUIRE(scaled.status == ScaleStatus::SCALED);
    REQUIRE(getJpegSize(scaled.data) == std::make_pair(50, 60));

    REQUIRE(scaleImage(makeBitmap(300, 300, 0), 100).status == ScaleStatus::BLANK);
}

#endif

TEST_CASE("scale image failure")
{
    std::vector<uint8_t> garbage(5000, 42);

    REQUIRE(scaleImage(garbage, 100).status == ScaleStatus::NOT_SUPPORTED);
    REQUIRE(scaleImage({}, 100).status == ScaleStatus::NOT_SUPPORTED);
    REQUIRE(scaleImageOrKeep(garbage, 100) == garbage);
}

TEST_CASE("detect blank image")
{
    auto isBlank = [](const std::vector<uint8_t>& bitmap) { return isBlankImage(bitmap.data() + 54, 30, 20, 92); };

    REQUIRE(isBlank(makeBitmap(30, 20, 0)));
    REQUIRE(isBlank(makeBitmap(30, 20, 5)));
    REQUIRE(!isBlank(makeBitmap(30, 20, 60)));
}

}
}
