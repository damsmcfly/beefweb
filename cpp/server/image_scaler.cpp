#include "image_scaler.hpp"

#include <stdlib.h>

namespace msrv {

std::vector<uint8_t> scaleImageOrKeep(std::vector<uint8_t> data, int32_t size)
{
    auto scaled = scaleImage(data, size);
    return scaled.status != ScaleStatus::NOT_SUPPORTED ? std::move(scaled.data) : std::move(data);
}

bool isBlankImage(const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t stride)
{
    // JPEG compression causes small differences
    constexpr int TOLERANCE = 12;

    for (uint32_t y = 0; y < height; y++)
    {
        auto row = pixels + static_cast<size_t>(y) * stride;

        for (uint32_t x = 0; x < width * 3; x++)
        {
            if (abs(static_cast<int>(row[x]) - static_cast<int>(pixels[x % 3])) > TOLERANCE)
                return false;
        }
    }

    return true;
}

}
