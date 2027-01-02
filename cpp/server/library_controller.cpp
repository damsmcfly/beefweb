#include "library_controller.hpp"
#include "async_response.hpp"
#include "content_type_map.hpp"
#include "artwork_helpers.hpp"
#include "player_api_parsers.hpp"
#include "player_api_json.hpp"
#include "router.hpp"
#include "work_queue.hpp"

#include <stdlib.h>

#include <algorithm>

namespace msrv {

namespace {

constexpr int32_t DEFAULT_COUNT = 100;
constexpr int32_t MAX_COUNT = 5000;

Json refToJson(const LibraryItemRef& ref)
{
    return Json{{"path", ref.path}, {"subsong", ref.subsong}};
}

Json groupToJson(const LibraryGroup& group, LibraryGroupType type)
{
    Json json;

    json["name"] = group.name;
    json["trackCount"] = group.trackCount;
    json["duration"] = group.duration;
    json["firstTrack"] = refToJson(group.firstTrack);

    if (type == LibraryGroupType::ALBUMS)
    {
        json["artist"] = group.artist;
        json["date"] = group.date;
    }
    else
    {
        json["albumCount"] = group.albumCount;
    }

    return json;
}

Json trackToJson(const LibraryTrack& track)
{
    auto json = refToJson(track.ref);

    json["title"] = track.title;
    json["artist"] = track.artist;
    json["albumArtist"] = track.albumArtist;
    json["album"] = track.album;
    json["date"] = track.date;
    json["discNumber"] = track.discNumber;
    json["trackNumber"] = track.trackNumber;
    json["duration"] = track.duration;

    return json;
}

LibraryFilter applySearch(LibraryFilter filter, const LibrarySearch& search)
{
    if (search)
        filter.found = search();

    return filter;
}

template<typename T, typename Func>
ResponsePtr makePage(const char* name, const std::vector<T>& items, const Range& range, Func toJson)
{
    auto total = items.size();
    auto begin = std::min(static_cast<size_t>(range.offset), total);
    auto end = std::min(begin + static_cast<size_t>(range.count), total);
    auto page = Json::array();

    for (auto i = begin; i < end; i++)
        page.push_back(toJson(items[i]));

    Json result;
    result["offset"] = begin;
    result["totalCount"] = total;
    result["items"] = std::move(page);

    return Response::json(Json{{name, std::move(result)}});
}

}

LibraryIndexCache::IndexPtr LibraryIndexCache::Snapshot::get()
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (!index_)
    {
        index_ = std::make_shared<LibraryIndex>(reader_());
        reader_ = nullptr;
    }

    return index_;
}

std::shared_ptr<LibraryIndexCache::Snapshot> LibraryIndexCache::getSnapshot()
{
    auto revision = player_->getLibraryInfo().revision;

    if (!snapshot_ || revision_ != revision)
    {
        snapshot_ = std::make_shared<Snapshot>(player_->createLibraryReader());
        revision_ = revision;
    }

    return snapshot_;
}

LibraryController::LibraryController(Request* request, Context context)
    : ControllerBase(request), context_(std::move(context))
{
}

LibraryController::~LibraryController() = default;

void LibraryController::checkAvailable()
{
    if (!context_.player->getLibraryInfo().isAvailable)
        throw InvalidRequestException("media library is not available");
}

LibraryFilter LibraryController::getFilter()
{
    LibraryFilter filter;

    auto getValue = [this](const char* name, bool* isSet, std::string* value) {
        if (auto param = optionalParam<std::string>(name))
        {
            *isSet = true;
            *value = std::move(*param);
        }
    };

    getValue("artist", &filter.hasArtist, &filter.artist);
    getValue("album", &filter.hasAlbum, &filter.album);
    getValue("genre", &filter.hasGenre, &filter.genre);
    getValue("composer", &filter.hasComposer, &filter.composer);
    getValue("label", &filter.hasLabel, &filter.label);
    getValue("style", &filter.hasStyle, &filter.style);
    getValue("path", &filter.hasRef, &filter.ref.path);

    filter.ref.subsong = optionalParam<int32_t>("subsong", 0);
    filter.query = optionalParam<std::string>("query", std::string());
    filter.search = optionalParam<std::string>("search", std::string());

    return filter;
}

LibrarySearch LibraryController::createSearch(const LibraryFilter& filter)
{
    return filter.search.empty() ? LibrarySearch() : context_.player->createLibrarySearch(filter.search);
}

LibraryItemRef LibraryController::getItemRef()
{
    LibraryItemRef ref;
    ref.path = param<std::string>("path");
    ref.subsong = optionalParam<int32_t>("subsong", 0);
    return ref;
}

Range LibraryController::getRange()
{
    auto offset = optionalParam<int32_t>("offset", 0);
    auto count = optionalParam<int32_t>("count", DEFAULT_COUNT);

    if (offset < 0 || count < 0 || count > MAX_COUNT)
        throw InvalidRequestException("offset or count is out of range");

    return Range(offset, count);
}

ResponsePtr LibraryController::getInfo()
{
    auto info = context_.player->getLibraryInfo();

    return Response::json({{"library", {
        {"isAvailable", info.isAvailable},
        {"isReady", info.isReady},
        {"revision", info.revision},
        // Allows clients to detect what is supported by this version
        {"features", {"artworkSize", "folderArtwork", "recentAlbums", "labels", "search", "playlistSearch", "trackInfo", "styles", "rating"}}
    }}});
}

ResponsePtr LibraryController::getGroups(LibraryGroupType type)
{
    checkAvailable();

    auto filter = getFilter();
    auto search = createSearch(filter);
    auto range = getRange();
    auto snapshot = context_.cache->getSnapshot();

    return runInQueue(context_.utilityQueue, [=] {
        auto index = snapshot->get();

        return makePage("groups", index->getGroups(type, applySearch(filter, search)), range, [type](const LibraryGroup& group) {
            return groupToJson(group, type);
        });
    });
}

ResponsePtr LibraryController::getRecentAlbums()
{
    checkAvailable();

    auto filter = getFilter();
    auto search = createSearch(filter);
    auto range = getRange();
    auto snapshot = context_.cache->getSnapshot();
    auto dates = context_.cache->albumDates();
    auto player = context_.player;
    auto queue = context_.utilityQueue;

    return runInQueue(queue, [=]() -> ResponsePtr {
        auto albums = snapshot->get()->getGroups(LibraryGroupType::ALBUMS, applySearch(filter, search));

        auto progress = dates->resolve(
            &albums,
            [player](const std::string& path) { return player->getLibraryFileTime(path); },
            [queue](std::function<void()> task) { queue->enqueue(std::move(task)); });

        if (!progress.isReady)
        {
            return Response::json({{"groups", {
                {"offset", 0},
                {"totalCount", 0},
                {"items", Json::array()},
                {"pending", {{"done", progress.done}, {"total", progress.total}}}
            }}});
        }

        std::stable_sort(albums.begin(), albums.end(), [](const LibraryGroup& left, const LibraryGroup& right) {
            return left.added > right.added;
        });

        return makePage("groups", albums, range, [](const LibraryGroup& album) {
            auto json = groupToJson(album, LibraryGroupType::ALBUMS);
            json["added"] = album.added;
            return json;
        });
    });
}

ResponsePtr LibraryController::getAlbums()
{
    auto sort = optionalParam<std::string>("sort", "name");

    if (sort == "added")
        return getRecentAlbums();

    if (sort != "name")
        throw InvalidRequestException("invalid sort order: " + sort);

    return getGroups(LibraryGroupType::ALBUMS);
}

ResponsePtr LibraryController::getArtists()
{
    return getGroups(LibraryGroupType::ARTISTS);
}

ResponsePtr LibraryController::getGenres()
{
    return getGroups(LibraryGroupType::GENRES);
}

ResponsePtr LibraryController::getComposers()
{
    return getGroups(LibraryGroupType::COMPOSERS);
}

ResponsePtr LibraryController::getStyles()
{
    return getGroups(LibraryGroupType::STYLES);
}

ResponsePtr LibraryController::getLabels()
{
    return getGroups(LibraryGroupType::LABELS);
}

ResponsePtr LibraryController::getTracks()
{
    checkAvailable();

    auto filter = getFilter();
    auto search = createSearch(filter);
    auto range = getRange();
    auto snapshot = context_.cache->getSnapshot();
    auto player = context_.player;
    std::shared_ptr<ColumnsQuery> ratingQuery;

    // Not a part of the index, because it changes more often than the library
    if (optionalParam<bool>("ratings", false))
        ratingQuery = player->createColumnsQuery({"%rating%"});

    return runInQueue(context_.utilityQueue, [=] {
        auto index = snapshot->get();

        return makePage("tracks", index->getTracks(applySearch(filter, search)), range, [&](const LibraryTrack* track) {
            auto json = trackToJson(*track);

            if (ratingQuery)
            {
                auto columns = player->getLibraryColumns(track->ref, ratingQuery.get());
                json["rating"] = columns.empty() ? 0 : ::atoi(columns[0].c_str());
            }

            return json;
        });
    });
}

ResponsePtr LibraryController::getTrackInfo()
{
    checkAvailable();

    auto ref = getItemRef();
    auto snapshot = context_.cache->getSnapshot();
    auto player = context_.player;
    std::shared_ptr<ColumnsQuery> query = player->createColumnsQuery(param<std::vector<std::string>>("columns"));

    return runInQueue(context_.utilityQueue, [=]() -> ResponsePtr {
        // Do not provide access to arbitrary files
        if (!snapshot->get()->find(ref))
            throw InvalidRequestException("no such item in media library");

        return Response::json({{"trackInfo", {{"columns", player->getLibraryColumns(ref, query.get())}}}});
    });
}

void LibraryController::rate()
{
    context_.settings->ensurePermissions(ApiPermissions::CHANGE_PLAYLISTS);
    checkAvailable();

    auto rating = param<int32_t>("rating");

    if (rating < 0 || rating > 5)
        throw InvalidRequestException("rating is out of range");

    context_.player->rateLibraryItem(getItemRef(), rating);
}

ResponsePtr LibraryController::getArtwork()
{
    checkAvailable();

    auto ref = getItemRef();
    auto size = getArtworkSize(this);
    auto snapshot = context_.cache->getSnapshot();
    auto player = context_.player;
    auto contentTypes = context_.contentTypes;

    return runInQueue(context_.utilityQueue, [=]() -> ResponsePtr {
        // Do not provide access to arbitrary files
        if (!snapshot->get()->find(ref))
            throw InvalidRequestException("no such item in media library");

        auto artwork = player->fetchLibraryArtwork(ref);

        if (artwork.fileData.empty())
            return Response::error(HttpStatus::S_404_NOT_FOUND, "no artwork found");

        return makeArtworkResponse(std::move(artwork.fileData), size, *contentTypes);
    });
}

ResponsePtr LibraryController::addToPlaylist()
{
    context_.settings->ensurePermissions(ApiPermissions::CHANGE_PLAYLISTS);
    checkAvailable();

    auto plref = param<PlaylistRef>("plref");
    auto filter = getFilter();

    if (!filter.hasArtist && !filter.hasAlbum && !filter.hasGenre && !filter.hasComposer && !filter.hasLabel
        && !filter.hasStyle && !filter.hasRef)
    {
        throw InvalidRequestException("one of artist, album, genre, composer, label, style or path parameters is required");
    }

    auto options = AddItemsOptions::NONE;

    if (optionalParam("replace", false))
        options |= AddItemsOptions::REPLACE;

    if (optionalParam("play", false))
        options |= AddItemsOptions::PLAY;

    auto snapshot = context_.cache->getSnapshot();
    auto player = context_.player;
    auto playerQueue = context_.playerQueue;
    auto promise = std::make_shared<boost::promise<ResponsePtr>>();
    auto result = promise->get_future();

    // Items are searched in background and added in player thread

    context_.utilityQueue->enqueue([=] {
        auto refs = std::make_shared<std::vector<LibraryItemRef>>();

        auto error = runSafely([&]() -> ResponsePtr {
            for (auto track : snapshot->get()->getTracks(filter))
                refs->push_back(track->ref);

            return refs->empty()
                ? Response::error(HttpStatus::S_404_NOT_FOUND, "no matching items found")
                : ResponsePtr();
        });

        if (error)
        {
            promise->set_value(std::move(error));
            return;
        }

        playerQueue->enqueue([=] {
            promise->set_value(runSafely([&]() -> ResponsePtr {
                player->addLibraryItems(plref, *refs, options);
                return Response::ok();
            }));
        });
    });

    return Response::async(std::move(result));
}

void LibraryController::defineRoutes(Router* router, Context context)
{
    auto routes = router->defineRoutes<LibraryController>();

    routes.createWith([=](Request* request) { return new LibraryController(request, context); });
    routes.useWorkQueue(context.playerQueue);
    routes.setPrefix("api/library");

    routes.get("", &LibraryController::getInfo);
    routes.get("albums", &LibraryController::getAlbums);
    routes.get("artists", &LibraryController::getArtists);
    routes.get("genres", &LibraryController::getGenres);
    routes.get("composers", &LibraryController::getComposers);
    routes.get("styles", &LibraryController::getStyles);
    routes.get("labels", &LibraryController::getLabels);
    routes.get("tracks", &LibraryController::getTracks);
    routes.get("track-info", &LibraryController::getTrackInfo);
    routes.get("artwork", &LibraryController::getArtwork);
    routes.post("rate", &LibraryController::rate);
    routes.post("add", ControllerAction<LibraryController>(&LibraryController::addToPlaylist));
}

}
