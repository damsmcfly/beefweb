#include "folder_artwork.hpp"
#include "library_index.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace msrv {

namespace {

constexpr int MAX_DEPTH = 2;
constexpr int MAX_VISITED = 13; // folders with hundreds of subfolders without any artwork should not take forever
constexpr size_t MAX_PICTURES = 3;
constexpr size_t MAX_SUBFOLDERS = 3;

using Names = std::vector<std::string>;

const Names COVER_NAMES{"cover", "folder", "front"};
const Names NOT_FRONT_NAMES{
    "back", "cd", "disc", "disk", "inlay", "inside", "tray", "matrix", "label", "small"};
const Names ARTWORK_FOLDERS{"cover", "art", "scan", "front", "image"};
const Names PICTURE_TYPES{"jpg", "jpeg", "png", "gif", "webp", "bmp"};
const Names TRACK_TYPES{
    "mp3", "flac", "m4a", "m4b", "mp4", "aac", "ogg", "oga", "opus", "wma", "ape", "wv", "mpc", "tak", "tta",
    "aiff", "aif", "wav", "dsf", "dff"};

bool isOneOf(const std::string& value, const Names& names)
{
    return std::find(names.begin(), names.end(), value) != names.end();
}

bool containsAny(const std::string& value, const Names& names)
{
    return std::any_of(names.begin(), names.end(), [&](const std::string& name) {
        return value.find(name) != std::string::npos;
    });
}

// Name is in lower case
std::pair<std::string, std::string> splitExtension(const std::string& name)
{
    auto dot = name.rfind('.');
    return dot != std::string::npos
        ? std::make_pair(name.substr(0, dot), name.substr(dot + 1))
        : std::make_pair(name, std::string());
}

// Values below COVER_RANKS are for pictures which are meant to be covers
constexpr int COVER_RANKS = 6;

int getRank(const std::string& baseName)
{
    for (size_t i = 0; i < COVER_NAMES.size(); i++)
    {
        if (baseName == COVER_NAMES[i])
            return static_cast<int>(i);
    }

    // Such as front-small.jpg or cover-back.jpg
    if (containsAny(baseName, NOT_FRONT_NAMES))
        return COVER_RANKS + 1;

    for (size_t i = 0; i < COVER_NAMES.size(); i++)
    {
        if (baseName.find(COVER_NAMES[i]) != std::string::npos)
            return static_cast<int>(COVER_NAMES.size() + i);
    }

    return COVER_RANKS;
}

struct Candidate
{
    int rank;
    std::string foldedName;
    std::string path;

    bool operator<(const Candidate& other) const
    {
        return std::tie(rank, foldedName) < std::tie(other.rank, other.foldedName);
    }
};

class Search
{
public:
    explicit Search(FolderArtworkSource* source)
        : source_(source)
    {
    }

    std::vector<uint8_t> run(const std::string& path, int depth)
    {
        if (++visited_ > MAX_VISITED)
            return {};

        bool isFirst = visited_ == 1;

        std::vector<Candidate> pictures;
        std::vector<Candidate> tracks;
        std::vector<Candidate> folders;

        for (auto& entry : source_->getEntries(path))
        {
            // Names with @ and # are used by NAS software
            if (entry.name.empty() || entry.name[0] == '.')
                continue;

            auto foldedName = foldText(entry.name);

            if (entry.isDirectory)
            {
                if (entry.name.find_first_of("@#$") != 0)
                    folders.push_back({containsAny(foldedName, ARTWORK_FOLDERS) ? 0 : 1, foldedName, entry.path});

                continue;
            }

            auto parts = splitExtension(foldedName);

            if (isOneOf(parts.second, PICTURE_TYPES))
                pictures.push_back({getRank(parts.first), foldedName, entry.path});
            else if (isOneOf(parts.second, TRACK_TYPES))
                tracks.push_back({0, foldedName, entry.path});
        }

        std::sort(pictures.begin(), pictures.end());
        std::sort(tracks.begin(), tracks.end());
        std::sort(folders.begin(), folders.end());

        auto firstOther = std::find_if(pictures.begin(), pictures.end(), [](const Candidate& picture) {
            return picture.rank >= COVER_RANKS;
        });

        auto result = readPictures(pictures.begin(), firstOther);

        // The first track could be an exception
        for (size_t i = 0; result.empty() && i < tracks.size() && i < (isFirst ? 2u : 1u); i++)
            result = source_->readTrackArtwork(tracks[i].path);

        if (result.empty())
            result = readPictures(firstOther, pictures.end());

        for (size_t i = 0; result.empty() && depth > 0 && i < folders.size() && i < MAX_SUBFOLDERS; i++)
            result = run(folders[i].path, depth - 1);

        return result;
    }

private:
    using Iterator = std::vector<Candidate>::const_iterator;

    std::vector<uint8_t> readPictures(Iterator begin, Iterator end)
    {
        for (size_t i = 0; begin != end && i < MAX_PICTURES; ++begin, i++)
        {
            auto data = source_->readPicture(begin->path);

            if (!data.empty())
                return data;
        }

        return {};
    }

    FolderArtworkSource* source_;
    int visited_ = 0;
};

}

std::vector<uint8_t> findFolderArtwork(FolderArtworkSource* source, const std::string& path)
{
    return Search(source).run(path, MAX_DEPTH);
}

}
