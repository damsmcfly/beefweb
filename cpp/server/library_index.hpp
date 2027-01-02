#pragma once

#include <stdint.h>

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace msrv {

struct LibraryItemRef
{
    std::string path;
    int32_t subsong = 0;
};

struct LibraryTrack
{
    LibraryItemRef ref;
    std::string title;
    std::string artist;
    std::string albumArtist;
    std::string album;
    std::string date;
    std::vector<std::string> genres;
    std::vector<std::string> composers;
    std::vector<std::string> styles;
    std::vector<std::string> labels;
    // Values of the tags, if there could be several
    std::vector<std::string> artists;
    std::vector<std::string> albumArtists;
    int32_t discNumber = 0;
    int32_t trackNumber = 0;
    double duration = 0;
    int64_t added = 0;    // unix time, zero if the player does not know it
    int64_t modified = 0; // the same for modification of the file
};

enum class LibraryGroupType
{
    ALBUMS,
    ARTISTS,
    GENRES,
    COMPOSERS,
    LABELS,
    STYLES,
};

// Conditions which are not set (has* == false) match everything
struct LibraryFilter
{
    bool hasArtist = false;
    bool hasAlbum = false;
    bool hasGenre = false;
    bool hasComposer = false;
    bool hasLabel = false;
    bool hasStyle = false;
    bool hasRef = false;

    std::string artist;
    std::string album;
    std::string genre;
    std::string composer;
    std::string label;
    std::string style;
    LibraryItemRef ref;
    std::string query; // words in names of groups, or in title, artist and album of tracks

    // Tracks which either contain these words or were found by the player
    std::string search;
    std::vector<LibraryItemRef> found;
};

struct LibraryGroup
{
    std::string name;
    std::string artist; // only for albums
    std::string date;   // only for albums
    int32_t albumCount = 0;
    int32_t trackCount = 0;
    double duration = 0;
    int64_t added = 0;    // of the newest track
    int64_t modified = 0; // of the first track
    LibraryItemRef firstTrack; // represents the group, e.g. for getting artwork
};

// Lower case without accents, so that "husker du" finds "Hüsker Dü".
// Input is UTF-8, unknown characters are preserved as they are.
std::string foldText(const std::string& text);

// Reads "2024-12-31 23:59:59" in local time zone, returns zero if it is anything else
int64_t parseLocalTime(const std::string& text);

// Immutable once created, so it could be used by multiple threads at the same time.
// Text comparison ignores case and accents.
class LibraryIndex
{
public:
    explicit LibraryIndex(std::vector<LibraryTrack> tracks);

    LibraryIndex(const LibraryIndex&) = delete;
    LibraryIndex& operator=(const LibraryIndex&) = delete;

    size_t size() const
    {
        return entries_.size();
    }

    // Sorted by album artist, date, album, disc and track number
    std::vector<const LibraryTrack*> getTracks(const LibraryFilter& filter) const;

    // Sorted by name. Tracks with missing genre, composer, label, style or album do not belong to any group.
    std::vector<LibraryGroup> getGroups(LibraryGroupType type, const LibraryFilter& filter) const;

    const LibraryTrack* find(const LibraryItemRef& ref) const;

private:
    using NameId = uint32_t;

    static constexpr NameId NO_NAME = UINT32_MAX;

    class NamePool
    {
    public:
        NameId add(const std::string& name);
        NameId find(const std::string& name) const;

        const std::string& name(NameId id) const
        {
            return names_[id];
        }

        const std::string& folded(NameId id) const
        {
            return folded_[id];
        }

    private:
        std::unordered_map<std::string, NameId> ids_;
        std::vector<std::string> names_;
        std::vector<std::string> folded_;
    };

    struct Entry
    {
        LibraryTrack track;
        std::string foldedTitle;
        std::string albumDate;
        NameId previousAlbumArtist = NO_NAME; // only if it was replaced to keep the album together
        std::vector<NameId> artists;
        std::vector<NameId> albumArtists;
        NameId artist = NO_NAME;
        NameId albumArtist = NO_NAME;
        NameId album = NO_NAME;
        std::vector<NameId> genres;
        std::vector<NameId> composers;
        std::vector<NameId> labels;
        std::vector<NameId> styles;
    };

    struct ResolvedFilter
    {
        bool matchesNothing = false;
        NameId artist = NO_NAME;
        NameId album = NO_NAME;
        NameId genre = NO_NAME;
        NameId composer = NO_NAME;
        NameId label = NO_NAME;
        NameId style = NO_NAME;
        const LibraryTrack* track = nullptr;
        std::vector<std::string> words;
        std::vector<std::string> searchWords;
        std::unordered_set<const LibraryTrack*> found;
    };

    static std::string makeKey(const LibraryItemRef& ref);

    ResolvedFilter resolve(const LibraryFilter& filter) const;
    bool matches(const Entry& entry, const ResolvedFilter& filter) const;
    bool matchesWords(const Entry& entry, const std::vector<std::string>& words) const;

    std::vector<Entry> entries_;
    NamePool artists_;
    NamePool albums_;
    NamePool genres_;
    NamePool composers_;
    NamePool labels_;
    NamePool styles_;
    std::unordered_map<std::string, size_t> byRef_;
};

}
