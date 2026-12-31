#include "library_controller.hpp"
#include "content_type_map.hpp"
#include "log.hpp"
#include "player_api_parsers.hpp"
#include "player_api_json.hpp"
#include "router.hpp"
#include "work_queue.hpp"

namespace msrv {

namespace {

constexpr int32_t DEFAULT_COUNT = 100;
constexpr int32_t MAX_COUNT = 5000;

ResponsePtr runSafely(const std::function<ResponsePtr()>& action)
{
    try
    {
        return action();
    }
    catch (InvalidRequestException& ex)
    {
        return Response::error(HttpStatus::S_400_BAD_REQUEST, ex.what());
    }
    catch (std::exception& ex)
    {
        logError("library request failed: %s", ex.what());
        return Response::error(HttpStatus::S_500_SERVER_ERROR, ex.what());
    }
}

ResponsePtr runInQueue(WorkQueue* queue, std::function<ResponsePtr()> action)
{
    auto promise = std::make_shared<boost::promise<ResponsePtr>>();
    auto result = promise->get_future();

    queue->enqueue([promise, action] { promise->set_value(runSafely(action)); });

    return Response::async(std::move(result));
}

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
    getValue("path", &filter.hasRef, &filter.ref.path);

    filter.ref.subsong = optionalParam<int32_t>("subsong", 0);
    filter.query = optionalParam<std::string>("query", std::string());

    return filter;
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
        {"revision", info.revision}
    }}});
}

ResponsePtr LibraryController::getGroups(LibraryGroupType type)
{
    checkAvailable();

    auto filter = getFilter();
    auto range = getRange();
    auto snapshot = context_.cache->getSnapshot();

    return runInQueue(context_.utilityQueue, [=] {
        auto index = snapshot->get();

        return makePage("groups", index->getGroups(type, filter), range, [type](const LibraryGroup& group) {
            return groupToJson(group, type);
        });
    });
}

ResponsePtr LibraryController::getAlbums()
{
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

ResponsePtr LibraryController::getTracks()
{
    checkAvailable();

    auto filter = getFilter();
    auto range = getRange();
    auto snapshot = context_.cache->getSnapshot();

    return runInQueue(context_.utilityQueue, [=] {
        auto index = snapshot->get();

        return makePage("tracks", index->getTracks(filter), range, [](const LibraryTrack* track) {
            return trackToJson(*track);
        });
    });
}

ResponsePtr LibraryController::getArtwork()
{
    checkAvailable();

    auto ref = getItemRef();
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

        const auto& contentType = contentTypes->byHeader(artwork.fileData);
        return Response::data(std::move(artwork.fileData), contentType);
    });
}

ResponsePtr LibraryController::addToPlaylist()
{
    context_.settings->ensurePermissions(ApiPermissions::CHANGE_PLAYLISTS);
    checkAvailable();

    auto plref = param<PlaylistRef>("plref");
    auto filter = getFilter();

    if (!filter.hasArtist && !filter.hasAlbum && !filter.hasGenre && !filter.hasComposer && !filter.hasRef)
        throw InvalidRequestException("one of artist, album, genre, composer or path parameters is required");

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
    routes.get("tracks", &LibraryController::getTracks);
    routes.get("artwork", &LibraryController::getArtwork);
    routes.post("add", ControllerAction<LibraryController>(&LibraryController::addToPlaylist));
}

}
