#include "player.hpp"

#include <atomic>
#include <stdlib.h>
#include <time.h>

namespace msrv {
namespace player_foobar2000 {

namespace {

// Starts with current time, so clients could detect changes made while player was not running
std::atomic<int64_t> libraryRevision{static_cast<int64_t>(::time(nullptr)) * 1000};

class LibraryEventAdapter : public library_callback
{
public:
    void on_items_added(metadb_handle_list_cref items) override
    {
        libraryRevision++;
    }

    void on_items_removed(metadb_handle_list_cref items) override
    {
        libraryRevision++;
    }

    void on_items_modified(metadb_handle_list_cref items) override
    {
        // Sent by components which provide display fields, such as playback statistics
        if (!is_modified_from_hook())
            libraryRevision++;
    }
};

library_callback_factory_t<LibraryEventAdapter> libraryEventAdapterFactory;

std::vector<std::string> getValues(const file_info& info, const char* field)
{
    std::vector<std::string> result;
    auto count = info.meta_get_count_by_name(field);

    for (t_size i = 0; i < count; i++)
    {
        auto value = info.meta_get(field, i);

        if (value && *value)
            result.emplace_back(value);
    }

    return result;
}

std::string getValue(const file_info& info, const char* field)
{
    std::string result;

    for (auto& value : getValues(info, field))
    {
        if (!result.empty())
            result.append(", ");

        result.append(value);
    }

    return result;
}

int32_t getNumber(const file_info& info, const char* field)
{
    // Works for "3/12" as well
    auto value = info.meta_get(field, 0);
    return value ? static_cast<int32_t>(::strtol(value, nullptr, 10)) : 0;
}

LibraryTrack makeTrack(const metadb_handle_ptr& handle)
{
    LibraryTrack track;

    track.ref.path = handle->get_path();
    track.ref.subsong = static_cast<int32_t>(handle->get_subsong_index());

    auto container = handle->get_info_ref();
    const file_info& info = container->info();

    track.title = getValue(info, "TITLE");
    track.artist = getValue(info, "ARTIST");
    track.albumArtist = getValue(info, "ALBUM ARTIST");
    track.album = getValue(info, "ALBUM");
    track.date = getValue(info, "DATE");
    track.genres = getValues(info, "GENRE");
    track.composers = getValues(info, "COMPOSER");
    track.discNumber = getNumber(info, "DISCNUMBER");
    track.trackNumber = getNumber(info, "TRACKNUMBER");
    track.duration = info.get_length();

    if (track.title.empty())
        track.title = pfc::string_filename(track.ref.path.c_str()).get_ptr();

    return track;
}

metadb_handle_ptr getHandle(const LibraryItemRef& ref)
{
    metadb_handle_ptr handle;
    metadb::get()->handle_create(
        handle, make_playable_location(ref.path.c_str(), static_cast<t_uint32>(ref.subsong)));
    return handle;
}

}

LibraryInfo PlayerImpl::getLibraryInfo()
{
    LibraryInfo info;

    auto libraryManager = library_manager::get();
    info.isAvailable = libraryManager->is_library_enabled();
    info.isReady = info.isAvailable;
    info.revision = libraryRevision;

    // Since version 2.0 library is loaded in background
    library_manager_v4::ptr libraryManagerV4;
    if (libraryManager->service_query_t(libraryManagerV4))
        info.isReady = info.isAvailable && libraryManagerV4->is_initialized();

    return info;
}

LibraryReader PlayerImpl::createLibraryReader()
{
    auto handles = std::make_shared<metadb_handle_list>();
    library_manager::get()->get_all_items(*handles);

    return [handles] {
        std::vector<LibraryTrack> tracks;
        auto count = handles->get_count();
        auto& aborter = fb2k::mainAborter();

        tracks.reserve(count);

        for (t_size i = 0; i < count; i++)
        {
            // Do not delay player shutdown
            if (i % 1000 == 0)
                aborter.check();

            tracks.emplace_back(makeTrack((*handles)[i]));
        }

        return tracks;
    };
}

ArtworkResult PlayerImpl::fetchLibraryArtwork(const LibraryItemRef& item)
{
    return readArtwork(getHandle(item), fb2k::mainAborter());
}

void PlayerImpl::addLibraryItems(
    const PlaylistRef& plref, const std::vector<LibraryItemRef>& items, AddItemsOptions options)
{
    auto playlist = playlists_->getIndex(plref);

    metadb_handle_list handles;
    handles.prealloc(items.size());

    for (auto& item : items)
        handles.add_item(getHandle(item));

    if (hasFlags(options, AddItemsOptions::REPLACE))
        playlistManager_->playlist_clear(playlist);

    auto index = playlistManager_->playlist_get_item_count(playlist);
    playlistManager_->playlist_insert_items(playlist, index, handles, bit_array_false());

    if (hasFlags(options, AddItemsOptions::PLAY))
    {
        playlistManager_->set_active_playlist(playlist);
        playlistManager_->playlist_execute_default_action(playlist, index);
    }
}

}
}
