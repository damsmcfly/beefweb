#pragma once

#include "content_type_map.hpp"
#include "controller.hpp"
#include "image_scaler.hpp"

namespace msrv {

constexpr int32_t MAX_ARTWORK_SIZE = 2000;

// Returns zero if original artwork is requested
template<typename Controller>
int32_t getArtworkSize(Controller* controller)
{
    auto size = controller->template optionalParam<int32_t>("size", 0);

    if (size < 0 || size > MAX_ARTWORK_SIZE)
        throw InvalidRequestException("size is out of range");

    return size;
}

inline ResponsePtr makeArtworkResponse(std::vector<uint8_t> data, int32_t size, const ContentTypeMap& contentTypes)
{
    if (size > 0)
        data = scaleImageOrKeep(std::move(data), size);

    const auto& contentType = contentTypes.byHeader(data);
    return Response::data(std::move(data), contentType);
}

}
