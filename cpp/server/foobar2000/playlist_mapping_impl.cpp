#include "playlist_mapping_impl.hpp"
#include "string_utils.hpp"

namespace msrv {
namespace player_foobar2000 {

namespace {

// {629B51AC-6374-45F9-9632-A6782C10C5F5}
constexpr GUID ID_PROPERTY = {0x629b51ac, 0x6374, 0x45f9, {0x96, 0x32, 0xa6, 0x78, 0x2c, 0x10, 0xc5, 0xf5}};

}

int32_t PlaylistMappingImpl::getCurrentIndex()
{
    return static_cast<int32_t>(playlistManager_->get_active_playlist());
}

int32_t PlaylistMappingImpl::getCount()
{
    return static_cast<int32_t>(playlistManager_->get_playlist_count());
}

std::string PlaylistMappingImpl::readId(int32_t index)
{
    pfc::array_t<char> buffer;
    return playlistManager_->playlist_get_property(index, ID_PROPERTY, buffer)
        ? std::string(buffer.get_ptr(), buffer.get_size())
        : std::string();
}

void PlaylistMappingImpl::writeId(int32_t index, const std::string& id)
{
    stream_reader_memblock_ref stream{id.data(), id.size()};

    playlistManager_->playlist_set_property(
        index,
        ID_PROPERTY,
        &stream,
        id.size(),
        fb2k::noAbort);
}
}
}
