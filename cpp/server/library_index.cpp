#include "library_index.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <algorithm>
#include <map>
#include <tuple>

namespace msrv {

namespace {

// Base letters for U+00C0 .. U+017F, space means that character is handled separately
const char LATIN_BASE[] =
    "aaaaaa ceeeeiiii" // 00C0
    " nooooo ouuuuy  " // 00D0
    "aaaaaa ceeeeiiii" // 00E0
    " nooooo ouuuuy y" // 00F0
    "aaaaaaccccccccdd" // 0100
    "ddeeeeeeeeeegggg" // 0110
    "gggghhhhiiiiiiii" // 0120
    "ii  jjkk lllllll" // 0130
    "lllnnnnnn   oooo" // 0140
    "oo  rrrrrrssssss" // 0150
    "ssttttttuuuuuuuu" // 0160
    "uuuuwwyyyzzzzzz "; // 0170

static_assert(sizeof(LATIN_BASE) == 0xC0 + 1, "invalid table size");

// Returns number of bytes in the character, or zero if it is malformed
size_t decodeChar(const std::string& text, size_t pos, uint32_t* outChar)
{
    auto byteAt = [&](size_t i) { return static_cast<uint8_t>(text[i]); };
    auto first = byteAt(pos);

    if (first < 0x80)
    {
        *outChar = first;
        return 1;
    }

    size_t length;
    uint32_t value;

    if ((first & 0xE0) == 0xC0)
    {
        length = 2;
        value = first & 0x1F;
    }
    else if ((first & 0xF0) == 0xE0)
    {
        length = 3;
        value = first & 0x0F;
    }
    else if ((first & 0xF8) == 0xF0)
    {
        length = 4;
        value = first & 0x07;
    }
    else
    {
        return 0;
    }

    if (pos + length > text.length())
        return 0;

    for (size_t i = 1; i < length; i++)
    {
        auto next = byteAt(pos + i);

        if ((next & 0xC0) != 0x80)
            return 0;

        value = (value << 6) | (next & 0x3F);
    }

    *outChar = value;
    return length;
}

void appendTwoByteChar(std::string* output, uint32_t value)
{
    output->push_back(static_cast<char>(0xC0 | (value >> 6)));
    output->push_back(static_cast<char>(0x80 | (value & 0x3F)));
}

const char* getReplacement(uint32_t value)
{
    switch (value)
    {
    case 0xC6:
    case 0xE6:
        return "ae";
    case 0xD0:
    case 0xF0:
        return "d";
    case 0xDE:
    case 0xFE:
        return "th";
    case 0xDF:
        return "ss";
    case 0x132:
    case 0x133:
        return "ij";
    case 0x138:
        return "k";
    case 0x149:
    case 0x14A:
    case 0x14B:
        return "n";
    case 0x152:
    case 0x153:
        return "oe";
    case 0x17F:
        return "s";
    case 0x2018:
    case 0x2019:
        return "'";
    case 0x201C:
    case 0x201D:
        return "\"";
    case 0x2010:
    case 0x2011:
    case 0x2013:
        return "-";
    default:
        return nullptr;
    }
}

std::vector<std::string> splitWords(const std::string& text)
{
    std::vector<std::string> words;
    std::string word;

    for (char ch : text)
    {
        if (ch != ' ' && ch != '\t')
        {
            word.push_back(ch);
        }
        else if (!word.empty())
        {
            words.push_back(std::move(word));
            word.clear();
        }
    }

    if (!word.empty())
        words.push_back(std::move(word));

    return words;
}

// Splits path to directory of the album and number of the disc, if it has a directory of its own, such as "CD1" or "Disc 2"
std::string getAlbumDirectory(const std::string& path, int32_t* disc)
{
    constexpr auto SEPARATORS = "/\\|";

    *disc = 0;

    auto end = path.find_last_of(SEPARATORS);
    if (end == std::string::npos)
        return std::string();

    auto directory = path.substr(0, end);
    auto start = directory.find_last_of(SEPARATORS);
    if (start == std::string::npos)
        return directory;

    auto name = foldText(directory.substr(start + 1));

    for (std::string word : {"cd", "disc", "disk"})
    {
        if (name.compare(0, word.length(), word) != 0)
            continue;

        auto pos = name.find_first_not_of(" ._-#", word.length());

        if (pos == std::string::npos || name[pos] < '0' || name[pos] > '9')
            continue;

        *disc = static_cast<int32_t>(::strtol(name.c_str() + pos, nullptr, 10));
        return directory.substr(0, start);
    }

    return directory;
}

// Removes guests: "Artist feat. Somebody"
std::string getMainArtist(const std::string& artist)
{
    std::string lower = artist;

    for (char& ch : lower)
    {
        if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch - 'A' + 'a');
    }

    auto end = artist.length();

    for (auto word : {" feat. ", " ft. ", " featuring ", " (feat", " [feat", " (ft", " [ft"})
    {
        auto pos = lower.find(word);

        if (pos != std::string::npos && pos > 0)
            end = std::min(end, pos);
    }

    return artist.substr(0, end);
}

// The most common one, if it belongs to more than a half of the tracks
class NameCounter
{
public:
    void add(const std::string& name, size_t index)
    {
        if (name.empty())
            return;

        auto& data = names_[foldText(name)];

        if (data.count++ == 0)
        {
            data.name = name;
            data.index = index;
        }

        total_++;
    }

    size_t size() const
    {
        return names_.size();
    }

    // Returns false if there is no such name, index is of a track which has it
    bool getMain(std::string* name, size_t* index) const
    {
        for (auto& kv : names_)
        {
            if (kv.second.count * 2 > total_)
            {
                *name = kv.second.name;
                *index = kv.second.index;
                return true;
            }
        }

        return false;
    }

private:
    struct Data
    {
        std::string name;
        size_t index = 0;
        size_t count = 0;
    };

    std::map<std::string, Data> names_;
    size_t total_ = 0;
};

// Album falls apart if its tracks have different album artists. This tag is often missing on albums by several artists,
// written in different ways, or contains everybody who took part in the track.
// Returns previous album artist for every track which got another one.
std::unordered_map<size_t, std::string> joinAlbums(std::vector<LibraryTrack>* tracks)
{
    struct Album
    {
        std::string directory;
        std::vector<size_t> indexes;
    };

    std::map<std::pair<std::string, std::string>, Album> albums;
    std::unordered_map<std::string, size_t> directorySizes;
    std::unordered_map<size_t, std::string> result;

    for (size_t i = 0; i < tracks->size(); i++)
    {
        auto& track = (*tracks)[i];
        int32_t disc;
        auto directory = getAlbumDirectory(track.ref.path, &disc);

        if (track.discNumber == 0)
            track.discNumber = disc;

        directorySizes[directory]++;

        if (track.album.empty())
            continue;

        auto& album = albums[{directory, foldText(track.album)}];
        album.directory = directory;
        album.indexes.push_back(i);
    }

    for (auto& kv : albums)
    {
        auto& indexes = kv.second.indexes;
        bool isJoined = true;

        // Nothing to do for most albums
        auto getArtist = [&](size_t i) -> const std::string& {
            auto& track = (*tracks)[i];
            return track.albumArtist.empty() ? track.artist : track.albumArtist;
        };

        for (auto i : indexes)
        {
            auto& first = getArtist(indexes[0]);
            auto& artist = getArtist(i);

            if (artist != first && foldText(artist) != foldText(first))
            {
                isJoined = false;
                break;
            }
        }

        if (isJoined)
            continue;

        NameCounter tagged, artists, mainArtists;
        std::map<std::pair<int32_t, int32_t>, std::string> titles;
        bool isSame = true;

        for (auto i : indexes)
        {
            auto& track = (*tracks)[i];
            tagged.add(track.albumArtist, i);
            artists.add(track.artist, i);
            mainArtists.add(getMainArtist(track.artist), i);

            // Different albums could have the same name, such as "Greatest Hits" in a directory with all of the music
            if (track.trackNumber > 0)
            {
                // The same song in two formats is fine
                auto title = foldText(track.artist + "\n" + track.title);
                auto added = titles.emplace(std::make_pair(track.discNumber, track.trackNumber), title);

                if (!added.second && added.first->second != title)
                    isSame = false;
            }
        }

        if (!isSame)
            continue;

        // Different album artists are usually there for a reason, unless directory belongs to this album
        if (tagged.size() > 1 && indexes.size() * 2 <= directorySizes[kv.second.directory])
            continue;

        std::string name = "Various Artists";
        std::vector<std::string> names = {name};
        size_t source = 0;

        if (artists.size() == 1 && artists.getMain(&name, &source))
        {
            names = (*tracks)[source].artists;
        }
        else if (tagged.getMain(&name, &source))
        {
            names = (*tracks)[source].albumArtists;
        }
        else if (mainArtists.getMain(&name, &source))
        {
            auto& track = (*tracks)[source];
            names = name == track.artist ? track.artists : std::vector<std::string>{name};
        }

        for (auto i : indexes)
        {
            auto& track = (*tracks)[i];
            result.emplace(i, getArtist(i));
            track.albumArtist = name;
            track.albumArtists = names;
        }
    }

    return result;
}

// Finds name which is not a part of a longer word
bool containsName(const std::string& text, const std::string& name)
{
    auto isWord = [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || static_cast<uint8_t>(ch) >= 0x80;
    };

    if (name.empty())
        return false;

    for (auto pos = text.find(name); pos != std::string::npos; pos = text.find(name, pos + 1))
    {
        auto end = pos + name.length();

        if ((pos == 0 || !isWord(text[pos - 1])) && (end == text.length() || !isWord(text[end])))
            return true;
    }

    return false;
}

// Album artist is often a single text such as "First & Second", while artist has a value for each of them.
// Uses these values for every track with the same album artist.
void splitAlbumArtists(std::vector<LibraryTrack>* tracks)
{
    std::unordered_map<std::string, std::vector<std::string>> known;

    for (auto& track : *tracks)
    {
        if (track.albumArtists.size() != 1 || track.artists.size() < 2)
            continue;

        auto text = foldText(track.albumArtist);
        std::vector<std::string> names;

        for (auto& artist : track.artists)
        {
            auto name = foldText(artist);

            if (name != text && containsName(text, name))
                names.push_back(artist);
        }

        auto& current = known[text];

        if (names.size() > 1 && names.size() > current.size())
            current = std::move(names);
    }

    if (known.empty())
        return;

    for (auto& track : *tracks)
    {
        if (track.albumArtists.size() != 1)
            continue;

        auto it = known.find(foldText(track.albumArtist));

        if (it != known.end() && !it->second.empty())
            track.albumArtists = it->second;
    }
}

bool contains(const std::string& text, const std::string& word)
{
    return text.find(word) != std::string::npos;
}

template<typename Ids, typename Id>
bool hasId(const Ids& ids, Id id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

}

std::string foldText(const std::string& text)
{
    std::string result;
    result.reserve(text.length());

    size_t pos = 0;

    while (pos < text.length())
    {
        uint32_t value;
        auto length = decodeChar(text, pos, &value);

        if (length == 0)
        {
            result.push_back(text[pos++]);
            continue;
        }

        if (value < 0x80)
        {
            auto ch = static_cast<char>(value);
            result.push_back(ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch);
        }
        else if (auto replacement = getReplacement(value))
        {
            result.append(replacement);
        }
        else if (value >= 0xC0 && value < 0x180 && LATIN_BASE[value - 0xC0] != ' ')
        {
            result.push_back(LATIN_BASE[value - 0xC0]);
        }
        else if (value >= 0x300 && value < 0x370)
        {
            // Combining accents
        }
        else if ((value >= 0x391 && value <= 0x3A9) || (value >= 0x410 && value <= 0x42F))
        {
            appendTwoByteChar(&result, value + 0x20);
        }
        else if (value >= 0x400 && value <= 0x40F)
        {
            appendTwoByteChar(&result, value + 0x50);
        }
        else
        {
            result.append(text, pos, length);
        }

        pos += length;
    }

    return result;
}

int64_t parseLocalTime(const std::string& text)
{
    tm time = {};

    auto count = ::sscanf(
        text.c_str(), "%4d-%2d-%2d %2d:%2d:%2d",
        &time.tm_year, &time.tm_mon, &time.tm_mday, &time.tm_hour, &time.tm_min, &time.tm_sec);

    if (count != 6 || time.tm_year < 1971 || time.tm_mon < 1 || time.tm_mon > 12)
        return 0;

    time.tm_year -= 1900;
    time.tm_mon -= 1;
    time.tm_isdst = -1;

    auto result = static_cast<int64_t>(::mktime(&time));
    return result > 0 ? result : 0;
}

LibraryIndex::NameId LibraryIndex::NamePool::add(const std::string& name)
{
    auto folded = foldText(name);
    auto result = ids_.emplace(folded, static_cast<NameId>(names_.size()));

    if (result.second)
    {
        names_.push_back(name);
        folded_.push_back(std::move(folded));
    }

    return result.first->second;
}

LibraryIndex::NameId LibraryIndex::NamePool::find(const std::string& name) const
{
    auto it = ids_.find(foldText(name));
    return it != ids_.end() ? it->second : NO_NAME;
}

LibraryIndex::LibraryIndex(std::vector<LibraryTrack> tracks)
{
    auto joined = joinAlbums(&tracks);
    splitAlbumArtists(&tracks);

    entries_.reserve(tracks.size());

    for (size_t i = 0; i < tracks.size(); i++)
    {
        auto& track = tracks[i];
        Entry entry;

        if (track.albumArtist.empty())
        {
            track.albumArtist = track.artist;
            track.albumArtists = track.artists;
        }

        entry.foldedTitle = foldText(track.title);
        entry.artist = artists_.add(track.artist);
        entry.albumArtist = artists_.add(track.albumArtist);

        auto it = joined.find(i);
        if (it != joined.end())
            entry.previousAlbumArtist = artists_.add(it->second);

        // Tags could have several values
        auto addArtists = [&](const std::vector<std::string>& names, NameId joinedName, std::vector<NameId>* ids) {
            for (auto& name : names)
            {
                auto id = artists_.add(name);
                if (!hasId(*ids, id))
                    ids->push_back(id);
            }

            if (ids->empty())
                ids->push_back(joinedName);
        };

        addArtists(track.artists, entry.artist, &entry.artists);
        addArtists(track.albumArtists, entry.albumArtist, &entry.albumArtists);
        entry.album = albums_.add(track.album);

        for (auto& genre : track.genres)
        {
            auto id = genres_.add(genre);
            if (!hasId(entry.genres, id))
                entry.genres.push_back(id);
        }

        for (auto& composer : track.composers)
        {
            auto id = composers_.add(composer);
            if (!hasId(entry.composers, id))
                entry.composers.push_back(id);
        }

        for (auto& style : track.styles)
        {
            auto id = styles_.add(style);
            if (!hasId(entry.styles, id))
                entry.styles.push_back(id);
        }

        for (auto& label : track.labels)
        {
            auto id = labels_.add(label);
            if (!hasId(entry.labels, id))
                entry.labels.push_back(id);
        }

        entry.track = std::move(track);
        entries_.push_back(std::move(entry));
    }

    // Tracks of a compilation could have different dates, but album needs a single one to stay together
    std::unordered_map<uint64_t, std::string> albumDates;

    for (auto& entry : entries_)
    {
        auto& date = albumDates[(static_cast<uint64_t>(entry.album) << 32) | entry.albumArtist];

        if (date.empty() || (!entry.track.date.empty() && entry.track.date < date))
            date = entry.track.date;
    }

    for (auto& entry : entries_)
        entry.albumDate = albumDates[(static_cast<uint64_t>(entry.album) << 32) | entry.albumArtist];

    std::sort(entries_.begin(), entries_.end(), [this](const Entry& left, const Entry& right) {
        if (left.albumArtist != right.albumArtist)
            return artists_.folded(left.albumArtist) < artists_.folded(right.albumArtist);

        if (left.album != right.album)
        {
            if (left.albumDate != right.albumDate)
                return left.albumDate < right.albumDate;

            return albums_.folded(left.album) < albums_.folded(right.album);
        }

        return std::tie(
                   left.track.discNumber, left.track.trackNumber, left.track.ref.path, left.track.ref.subsong)
            < std::tie(
                   right.track.discNumber, right.track.trackNumber, right.track.ref.path, right.track.ref.subsong);
    });

    byRef_.reserve(entries_.size());

    for (size_t i = 0; i < entries_.size(); i++)
        byRef_.emplace(makeKey(entries_[i].track.ref), i);
}

std::string LibraryIndex::makeKey(const LibraryItemRef& ref)
{
    return std::to_string(ref.subsong) + ":" + ref.path;
}

const LibraryTrack* LibraryIndex::find(const LibraryItemRef& ref) const
{
    auto it = byRef_.find(makeKey(ref));
    return it != byRef_.end() ? &entries_[it->second].track : nullptr;
}

LibraryIndex::ResolvedFilter LibraryIndex::resolve(const LibraryFilter& filter) const
{
    ResolvedFilter result;

    auto resolveName = [&](bool isSet, const NamePool& pool, const std::string& name, NameId* id) {
        if (!isSet)
            return;

        *id = pool.find(name);

        if (*id == NO_NAME)
            result.matchesNothing = true;
    };

    resolveName(filter.hasArtist, artists_, filter.artist, &result.artist);
    resolveName(filter.hasAlbum, albums_, filter.album, &result.album);
    resolveName(filter.hasGenre, genres_, filter.genre, &result.genre);
    resolveName(filter.hasComposer, composers_, filter.composer, &result.composer);
    resolveName(filter.hasStyle, styles_, filter.style, &result.style);
    resolveName(filter.hasLabel, labels_, filter.label, &result.label);

    // Clients do not know about joined albums, and ask for artist or album artist of the track
    if (result.artist != NO_NAME && result.album != NO_NAME)
    {
        auto albumArtist = result.artist;

        for (auto& entry : entries_)
        {
            if (entry.album != result.album)
                continue;

            if (entry.albumArtist == result.artist)
            {
                albumArtist = result.artist;
                break;
            }

            if (entry.previousAlbumArtist != NO_NAME
                && (entry.previousAlbumArtist == result.artist || entry.artist == result.artist))
            {
                albumArtist = entry.albumArtist;
            }
        }

        result.artist = albumArtist;
    }

    if (filter.hasRef)
    {
        result.track = find(filter.ref);

        if (!result.track)
            result.matchesNothing = true;
    }

    result.words = splitWords(foldText(filter.query));
    result.searchWords = splitWords(foldText(filter.search));

    if (!result.searchWords.empty())
    {
        result.found.reserve(filter.found.size());

        for (auto& ref : filter.found)
        {
            if (auto track = find(ref))
                result.found.insert(track);
        }
    }

    return result;
}

bool LibraryIndex::matches(const Entry& entry, const ResolvedFilter& filter) const
{
    if (filter.matchesNothing)
        return false;

    if (filter.track && filter.track != &entry.track)
        return false;

    if (filter.artist != NO_NAME && entry.albumArtist != filter.artist && entry.artist != filter.artist
        && !hasId(entry.albumArtists, filter.artist) && !hasId(entry.artists, filter.artist))
    {
        return false;
    }

    if (filter.album != NO_NAME && entry.album != filter.album)
        return false;

    if (filter.genre != NO_NAME && !hasId(entry.genres, filter.genre))
        return false;

    if (filter.composer != NO_NAME && !hasId(entry.composers, filter.composer))
        return false;

    if (filter.style != NO_NAME && !hasId(entry.styles, filter.style))
        return false;

    if (filter.label != NO_NAME && !hasId(entry.labels, filter.label))
        return false;

    return filter.searchWords.empty()
        || filter.found.count(&entry.track) != 0
        || matchesWords(entry, filter.searchWords);
}

bool LibraryIndex::matchesWords(const Entry& entry, const std::vector<std::string>& words) const
{
    return std::all_of(words.begin(), words.end(), [&](const std::string& word) {
        return contains(entry.foldedTitle, word)
            || contains(artists_.folded(entry.artist), word)
            || contains(artists_.folded(entry.albumArtist), word)
            || contains(albums_.folded(entry.album), word);
    });
}

std::vector<const LibraryTrack*> LibraryIndex::getTracks(const LibraryFilter& filter) const
{
    std::vector<const LibraryTrack*> result;
    auto resolved = resolve(filter);

    for (auto& entry : entries_)
    {
        if (matches(entry, resolved) && matchesWords(entry, resolved.words))
            result.push_back(&entry.track);
    }

    return result;
}

std::vector<LibraryGroup> LibraryIndex::getGroups(LibraryGroupType type, const LibraryFilter& filter) const
{
    struct GroupData
    {
        LibraryGroup group;
        NameId lastAlbum = NO_NAME;
        NameId lastAlbumArtist = NO_NAME;
    };

    // Sort key is folded name, then folded artist for albums
    using Key = std::pair<std::string, std::string>;

    std::map<Key, GroupData> groups;
    std::unordered_map<uint64_t, GroupData*> byId;
    auto resolved = resolve(filter);

    auto addToGroup = [&](const Entry& entry, NameId id, NameId artistId, const NamePool& pool) {
        const auto& foldedName = pool.folded(id);

        // Albums could be found by artist as well
        auto isFound = std::all_of(resolved.words.begin(), resolved.words.end(), [&](const std::string& word) {
            return contains(foldedName, word)
                || (artistId != NO_NAME && contains(artists_.folded(artistId), word));
        });

        if (!isFound)
            return;

        auto& data = byId[(static_cast<uint64_t>(id) << 32) | artistId];

        if (!data)
        {
            Key key(foldedName, artistId != NO_NAME ? artists_.folded(artistId) : std::string());
            data = &groups[std::move(key)];
            data->group.name = pool.name(id);
            data->group.firstTrack = entry.track.ref;
            data->group.modified = entry.track.modified;

            if (artistId != NO_NAME)
                data->group.artist = artists_.name(artistId);
        }

        auto& group = data->group;

        group.trackCount++;
        group.duration += entry.track.duration;
        group.added = std::max(group.added, entry.track.added);

        if (artistId != NO_NAME && group.date.empty())
            group.date = entry.albumDate;

        // Entries are sorted by album
        if (!entry.track.album.empty()
            && (data->lastAlbum != entry.album || data->lastAlbumArtist != entry.albumArtist))
        {
            data->lastAlbum = entry.album;
            data->lastAlbumArtist = entry.albumArtist;
            group.albumCount++;
        }
    };

    for (auto& entry : entries_)
    {
        if (!matches(entry, resolved))
            continue;

        switch (type)
        {
        case LibraryGroupType::ALBUMS:
            if (!entry.track.album.empty())
                addToGroup(entry, entry.album, entry.albumArtist, albums_);
            break;

        case LibraryGroupType::ARTISTS:
            for (auto id : entry.albumArtists)
                addToGroup(entry, id, NO_NAME, artists_);
            break;

        case LibraryGroupType::GENRES:
            for (auto id : entry.genres)
                addToGroup(entry, id, NO_NAME, genres_);
            break;

        case LibraryGroupType::COMPOSERS:
            for (auto id : entry.composers)
                addToGroup(entry, id, NO_NAME, composers_);
            break;

        case LibraryGroupType::STYLES:
            for (auto id : entry.styles)
                addToGroup(entry, id, NO_NAME, styles_);
            break;

        case LibraryGroupType::LABELS:
            for (auto id : entry.labels)
                addToGroup(entry, id, NO_NAME, labels_);
            break;
        }
    }

    std::vector<LibraryGroup> result;
    result.reserve(groups.size());

    for (auto& kv : groups)
        result.push_back(std::move(kv.second.group));

    return result;
}

}
