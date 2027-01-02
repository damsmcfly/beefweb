#include "player.hpp"
#include "charset.hpp"

#include <atomic>
#include <memory>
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

constexpr int64_t toUnixTime(t_filetimestamp time)
{
    // Counted in 100 ns units since 1601
    constexpr t_filetimestamp UNIX_EPOCH = 116444736000000000ULL;

    return time != filetimestamp_invalid && time > UNIX_EPOCH
        ? static_cast<int64_t>((time - UNIX_EPOCH) / 10000000)
        : 0;
}

LibraryTrack makeTrack(
    const metadb_handle_ptr& handle, const service_ptr_t<titleformat_object>& addedFormat, pfc::string8* buffer)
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
    track.artists = getValues(info, "ARTIST");
    track.albumArtists = getValues(info, "ALBUM ARTIST");
    track.genres = getValues(info, "GENRE");
    track.styles = getValues(info, "STYLE");
    track.composers = getValues(info, "COMPOSER");

    // There is no common name for this tag
    for (auto field : {"PUBLISHER", "LABEL", "ORGANIZATION"})
    {
        track.labels = getValues(info, field);

        if (!track.labels.empty())
            break;
    }

    track.discNumber = getNumber(info, "DISCNUMBER");
    track.trackNumber = getNumber(info, "TRACKNUMBER");
    track.duration = info.get_length();
    track.modified = toUnixTime(handle->get_filestats().m_timestamp);

    // Provided by playback statistics component, if it is installed
    if (addedFormat.is_valid() && handle->format_title(nullptr, *buffer, addedFormat, nullptr))
        track.added = parseLocalTime(buffer->get_ptr());

    if (track.title.empty())
        track.title = pfc::string_filename(track.ref.path.c_str()).get_ptr();

    return track;
}

// Returns null if the query is not valid, such as half of a query while the user is still typing
search_filter_v2::ptr createSearchFilter(const std::string& query)
{
    try
    {
        return search_filter_manager_v2::get()->create_ex(
            query.c_str(),
            nullptr,
            search_filter_manager_v2::KFlagAllowSort | search_filter_manager_v2::KFlagSuppressNotify);
    }
    catch (std::exception&)
    {
        return search_filter_v2::ptr();
    }
}

std::vector<int32_t> findItems(const search_filter_v2::ptr& filter, const metadb_handle_list& handles)
{
    std::vector<int32_t> result;
    auto count = handles.get_count();

    if (count == 0)
        return result;

    std::unique_ptr<bool[]> matches(new bool[count]());
    filter->test_multi_ex(handles, matches.get(), fb2k::mainAborter());

    for (t_size i = 0; i < count; i++)
    {
        if (matches[i])
            result.push_back(static_cast<int32_t>(i));
    }

    return result;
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

    service_ptr_t<titleformat_object> addedFormat;
    titleFormatCompiler_->compile(addedFormat, "[%added%]");

    return [handles, addedFormat] {
        pfc::string8 buffer;
        std::vector<LibraryTrack> tracks;
        auto count = handles->get_count();
        auto& aborter = fb2k::mainAborter();

        tracks.reserve(count);

        for (t_size i = 0; i < count; i++)
        {
            // Do not delay player shutdown
            if (i % 1000 == 0)
                aborter.check();

            tracks.emplace_back(makeTrack((*handles)[i], addedFormat, &buffer));
        }

        return tracks;
    };
}

LibrarySearch PlayerImpl::createLibrarySearch(const std::string& query)
{
    auto filter = createSearchFilter(query);

    if (filter.is_empty())
        return LibrarySearch();

    auto handles = std::make_shared<metadb_handle_list>();
    library_manager::get()->get_all_items(*handles);

    return [filter, handles] {
        std::vector<LibraryItemRef> result;

        for (auto index : findItems(filter, *handles))
        {
            auto& handle = (*handles)[index];
            LibraryItemRef ref;
            ref.path = handle->get_path();
            ref.subsong = static_cast<int32_t>(handle->get_subsong_index());
            result.push_back(std::move(ref));
        }

        return result;
    };
}

PlaylistSearch PlayerImpl::createPlaylistSearch(const PlaylistRef& plref, const std::string& query)
{
    auto playlist = playlists_->getIndex(plref);
    auto filter = createSearchFilter(query);

    if (filter.is_empty())
        return PlaylistSearch();

    auto handles = std::make_shared<metadb_handle_list>();
    playlistManager_->playlist_get_all_items(playlist, *handles);

    return [filter, handles] { return findItems(filter, *handles); };
}

std::vector<std::string> PlayerImpl::getLibraryColumns(const LibraryItemRef& item, ColumnsQuery* query)
{
    auto queryImpl = dynamic_cast<ColumnsQueryImpl*>(query);
    if (!queryImpl)
        throw std::logic_error("ColumnsQueryImpl is required");

    std::vector<std::string> result;
    result.reserve(queryImpl->columns.size());

    auto handle = getHandle(item);
    pfc::string8 buffer;

    for (auto& column : queryImpl->columns)
    {
        handle->format_title(nullptr, buffer, column, nullptr);
        result.emplace_back(buffer.get_ptr(), buffer.get_length());
    }

    return result;
}

ArtworkResult PlayerImpl::fetchLibraryArtwork(const LibraryItemRef& item)
{
    return readArtwork(getHandle(item), fb2k::mainAborter());
}

ArtworkResult PlayerImpl::fetchFileArtwork(const std::string& path)
{
    // Only reads tags of the file. Album art manager would also look for many other files in the same directory,
    // which is slow for network drives, and not needed since the caller knows what is there.
    auto& aborter = fb2k::mainAborter();
    pfc::string8 canonicalPath;

    filesystem::g_get_canonical_path(path.c_str(), canonicalPath);

    auto extractor = album_art_extractor::g_open(nullptr, canonicalPath.get_ptr(), aborter);
    service_ptr_t<album_art_data> artData;

    if (extractor.is_empty() || !extractor->query(album_art_ids::cover_front, artData, aborter))
        return ArtworkResult();

    return ArtworkResult(artData->get_ptr(), artData->get_size());
}

ArtworkReader PlayerImpl::createArtworkReader(const ArtworkQuery& query)
{
    auto playlist = playlists_->getIndex(query.playlist);
    metadb_handle_ptr handle;

    if (!playlistManager_->playlist_get_item_handle(handle, playlist, query.index))
        throw InvalidRequestException("playlist item index is out of range");

    return [this, handle] { return readArtwork(handle, fb2k::mainAborter()); };
}

int64_t PlayerImpl::getLibraryFileTime(const std::string& path)
{
    fb2k::mainAborter().check();

#ifdef MSRV_OS_WINDOWS
    pfc::string8 nativePath;

    if (!extract_native_path_ex(path.c_str(), nativePath))
        return 0;

    WIN32_FILE_ATTRIBUTE_DATA data;

    if (!::GetFileAttributesExW(utf8To16(nativePath.get_ptr()).c_str(), GetFileExInfoStandard, &data))
        return 0;

    return toUnixTime(
        (static_cast<t_filetimestamp>(data.ftCreationTime.dwHighDateTime) << 32)
        | data.ftCreationTime.dwLowDateTime);
#else
    return 0;
#endif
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
