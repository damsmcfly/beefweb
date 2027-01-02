#pragma once

#include "album_dates.hpp"
#include "controller.hpp"
#include "library_index.hpp"
#include "player_api.hpp"
#include "settings.hpp"

#include <memory>
#include <mutex>

namespace msrv {

class ContentTypeMap;
class Router;
class WorkQueue;

// Creates index on first use and reuses it until library is changed
class LibraryIndexCache
{
public:
    using IndexPtr = std::shared_ptr<const LibraryIndex>;

    // Could be called from any thread. The first call takes a while.
    class Snapshot
    {
    public:
        explicit Snapshot(LibraryReader reader)
            : reader_(std::move(reader))
        {
        }

        IndexPtr get();

    private:
        std::mutex mutex_;
        LibraryReader reader_;
        IndexPtr index_;

        MSRV_NO_COPY_AND_ASSIGN(Snapshot);
    };

    explicit LibraryIndexCache(Player* player)
        : player_(player)
    {
    }

    // Should be called from player thread
    std::shared_ptr<Snapshot> getSnapshot();

    // Kept when library is changed, since most of the albums stay the same
    const std::shared_ptr<AlbumDates>& albumDates() const
    {
        return albumDates_;
    }

private:
    Player* player_;
    int64_t revision_ = -1;
    std::shared_ptr<Snapshot> snapshot_;
    std::shared_ptr<AlbumDates> albumDates_ = std::make_shared<AlbumDates>();

    MSRV_NO_COPY_AND_ASSIGN(LibraryIndexCache);
};

class LibraryController : public ControllerBase
{
public:
    struct Context
    {
        Player* player;
        WorkQueue* playerQueue;
        WorkQueue* utilityQueue;
        LibraryIndexCache* cache;
        const ContentTypeMap* contentTypes;
        SettingsDataPtr settings;
    };

    LibraryController(Request* request, Context context);
    ~LibraryController();

    ResponsePtr getInfo();
    ResponsePtr getAlbums();
    ResponsePtr getArtists();
    ResponsePtr getGenres();
    ResponsePtr getComposers();
    ResponsePtr getLabels();
    ResponsePtr getStyles();
    ResponsePtr getTracks();
    ResponsePtr getTrackInfo();
    void rate();
    ResponsePtr getArtwork();
    ResponsePtr addToPlaylist();

    static void defineRoutes(Router* router, Context context);

private:
    void checkAvailable();
    LibraryFilter getFilter();
    LibrarySearch createSearch(const LibraryFilter& filter);
    LibraryItemRef getItemRef();
    Range getRange();

    ResponsePtr getGroups(LibraryGroupType type);
    ResponsePtr getRecentAlbums();

    Context context_;

    MSRV_NO_COPY_AND_ASSIGN(LibraryController);
};

}
