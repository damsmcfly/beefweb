#include "browser_controller.hpp"
#include "artwork_helpers.hpp"
#include "folder_artwork.hpp"
#include "log.hpp"
#include "player_api.hpp"
#include "settings.hpp"
#include "router.hpp"
#include "file_system.hpp"

namespace msrv {

namespace {

struct FileSystemEntry
{
    std::string name;
    std::string path;
    FileType type;
    ::int64_t size;
    ::int64_t timestamp;
};

FileSystemEntry makeFsEntry(const Path& name, const Path& path, const FileInfo& info)
{
    FileSystemEntry entry;
    entry.name = pathToUtf8(name);
    entry.path = pathToUtf8(path);
    entry.size = info.type == FileType::REGULAR ? info.size : -1;
    entry.type = info.type;
    entry.timestamp = info.timestamp;
    return entry;
}

const char* getTypeCode(FileType value)
{
    switch (value)
    {
    case FileType::REGULAR:
        return "F";

    case FileType::DIRECTORY:
        return "D";

    default:
        return "O";
    }
}

void to_json(Json& json, const FileSystemEntry& value)
{
    json["name"] = value.name;
    json["path"] = value.path;
    json["type"] = getTypeCode(value.type);
    json["timestamp"] = value.timestamp;
    json["size"] = value.size;
}

inline std::string pathSeparator()
{
    return std::string(1, static_cast<char>(Path::preferred_separator));
}

constexpr int64_t MIN_PICTURE_BYTES = 1000;
constexpr int64_t MAX_PICTURE_BYTES = 64 * 1024 * 1024;

class DiskArtworkSource : public FolderArtworkSource
{
public:
    DiskArtworkSource(Player* player, const ContentTypeMap& contentTypes, int32_t size)
        : player_(player), contentTypes_(contentTypes), size_(size)
    {
    }

    std::vector<FolderEntry> getEntries(const std::string& path) override
    {
        std::vector<FolderEntry> result;
        boost::system::error_code ec;
        fs::directory_iterator it(pathFromUtf8(path), ec);

        // A drive could be not ready yet, client should try again later
        if (ec && isFirst_)
            throw std::runtime_error("failed to read directory: " + path);

        isFirst_ = false;

        while (!ec && it != fs::directory_iterator())
        {
            boost::system::error_code statusError;

            FolderEntry entry;
            entry.name = pathToUtf8(it->path().filename());
            entry.path = pathToUtf8(it->path());
            entry.isDirectory = it->status(statusError).type() == fs::directory_file;
            result.push_back(std::move(entry));

            it.increment(ec);
        }

        return result;
    }

    std::vector<uint8_t> readPicture(const std::string& path) override
    {
        auto file = file_io::open(pathFromUtf8(path));

        if (!file)
            return {};

        auto info = file_io::queryInfo(file.get());

        // There are also leftover files without any content
        if (info.size < MIN_PICTURE_BYTES || info.size > MAX_PICTURE_BYTES)
            return {};

        return scale(file_io::readToEnd(file.get()));
    }

    std::vector<uint8_t> readTrackArtwork(const std::string& path) override
    {
        try
        {
            return scale(player_->fetchFileArtwork(path).fileData);
        }
        catch (std::exception& ex)
        {
            logDebug("failed to get artwork: %s", ex.what());
            return {};
        }
    }

private:
    std::vector<uint8_t> scale(std::vector<uint8_t> data) const
    {
        // Required to detect blank pictures, even if the original one is returned
        auto scaled = scaleImage(data, size_ > 0 ? size_ : 100);

        switch (scaled.status)
        {
        case ScaleStatus::SCALED:
            return size_ > 0 ? std::move(scaled.data) : std::move(data);

        case ScaleStatus::BLANK:
            return {};

        default:
            return isPicture(data) ? std::move(data) : std::vector<uint8_t>();
        }
    }

    bool isPicture(const std::vector<uint8_t>& data) const
    {
        static const char WEBP[] = "WEBP";

        return (data.size() > 12 && std::equal(WEBP, WEBP + 4, data.begin() + 8))
            || contentTypes_.byHeader(data).compare(0, 6, "image/") == 0;
    }

    Player* player_;
    const ContentTypeMap& contentTypes_;
    int32_t size_;
    bool isFirst_ = true;
};

}

BrowserController::BrowserController(
    Request* request, Player* player, const ContentTypeMap& contentTypes, SettingsDataPtr settings)
    : ControllerBase(request), player_(player), contentTypes_(contentTypes), settings_(settings)
{
}

BrowserController::~BrowserController() = default;

ResponsePtr BrowserController::getRoots()
{
    std::vector<FileSystemEntry> roots;

    for (auto& dir : settings_->musicDirs)
    {
        auto info = file_io::tryQueryInfo(dir);

        if (info && info->type == FileType::DIRECTORY)
            roots.emplace_back(makeFsEntry(dir, dir, *info));
    }

    return Response::json({ {"roots", roots}, {"pathSeparator", pathSeparator()} });
}

ResponsePtr BrowserController::getEntries()
{
    auto requestedPath = param<std::string>("path");
    auto normalizedPath = pathFromUtf8(requestedPath).lexically_normal();

    if (!settings_->isAllowedPath(normalizedPath))
        return Response::error(HttpStatus::S_403_FORBIDDEN, "listing directory is not allowed");

    std::vector<FileSystemEntry> entries;
    boost::system::error_code ec;

    for (auto& entry : fs::directory_iterator(normalizedPath, ec))
    {
        auto& path = entry.path();
        auto info = file_io::tryQueryInfo(path);

        if (info && info->type != FileType::UNKNOWN)
            entries.emplace_back(makeFsEntry(path.filename(), path, *info));
    }

    return Response::json({ {"entries", entries}, {"pathSeparator", pathSeparator()} });
}

ResponsePtr BrowserController::getArtwork()
{
    auto requestedPath = param<std::string>("path");
    auto normalizedPath = pathFromUtf8(requestedPath).lexically_normal();
    auto size = getArtworkSize(this);

    if (!settings_->isAllowedPath(normalizedPath))
        return Response::error(HttpStatus::S_403_FORBIDDEN, "reading directory is not allowed");

    DiskArtworkSource source(player_, contentTypes_, size);

    auto data = findFolderArtwork(&source, pathToUtf8(normalizedPath));

    if (data.empty())
        return Response::error(HttpStatus::S_404_NOT_FOUND, "no artwork found");

    // Already has the right size
    return makeArtworkResponse(std::move(data), 0, contentTypes_);
}

void BrowserController::defineRoutes(
    Router* router, WorkQueue* workQueue, Player* player, const ContentTypeMap& contentTypes,
    SettingsDataPtr settings)
{
    auto routes = router->defineRoutes<BrowserController>();

    auto types = &contentTypes;

    routes.createWith([=](Request* request) {
        return new BrowserController(request, player, *types, settings);
    });

    routes.useWorkQueue(workQueue);

    routes.setPrefix("api/browser");

    routes.get("roots", &BrowserController::getRoots);
    routes.get("entries", &BrowserController::getEntries);
    routes.get("artwork", &BrowserController::getArtwork);
}

}
