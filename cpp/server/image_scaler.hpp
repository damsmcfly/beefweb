#pragma once

#include <stdint.h>

#include <vector>

namespace msrv {

enum class ScaleStatus
{
    SCALED,
    BLANK,         // scaled as well, but has the same color all over
    NOT_SUPPORTED, // unknown format, or there is no scaler for this platform
};

struct ScaledImage
{
    ScaleStatus status = ScaleStatus::NOT_SUPPORTED;
    std::vector<uint8_t> data; // JPEG, empty if not supported
};

// Makes the shorter side of the image equal to size. Small images are not enlarged.
// Could be called from any thread.
ScaledImage scaleImage(const std::vector<uint8_t>& data, int32_t size);

// The same, but returns original data if it is not possible to scale it
std::vector<uint8_t> scaleImageOrKeep(std::vector<uint8_t> data, int32_t size);

// Used by platform-specific code. Rows of 24-bit pixels are aligned to stride.
bool isBlankImage(const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t stride);

}
