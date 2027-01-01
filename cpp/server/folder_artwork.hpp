#pragma once

#include <stdint.h>

#include <string>
#include <vector>

namespace msrv {

struct FolderEntry
{
    std::string name;
    std::string path;
    bool isDirectory = false;
};

// Everything is allowed to fail: a missing or damaged file means that the next one is tried
class FolderArtworkSource
{
public:
    virtual ~FolderArtworkSource() = default;

    virtual std::vector<FolderEntry> getEntries(const std::string& path) = 0;

    // Both return empty result if there is no usable picture
    virtual std::vector<uint8_t> readPicture(const std::string& path) = 0;
    virtual std::vector<uint8_t> readTrackArtwork(const std::string& path) = 0;
};

// Finds a picture which represents the folder: cover.*, folder.* or front.*, then artwork of a track,
// then any other picture, then the same in subfolders, so it works for genre/artist/album as well.
std::vector<uint8_t> findFolderArtwork(FolderArtworkSource* source, const std::string& path);

}
