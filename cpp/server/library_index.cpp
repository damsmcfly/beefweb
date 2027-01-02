#include "library_index.hpp"

#include <stdio.h>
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

std::string getDirectory(const std::string& path)
{
    auto end = path.find_last_of("/\\|");
    return end != std::string::npos ? path.substr(0, end) : std::string();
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

// Albums by several artists are often missing the album artist, and would fall apart into an album for each of them.
// Returns true for every track which got another album artist.
std::vector<bool> joinAlbums(std::vector<LibraryTrack>* tracks)
{
    std::map<std::pair<std::string, std::string>, std::vector<size_t>> albums;
    std::vector<bool> result(tracks->size());

    for (size_t i = 0; i < tracks->size(); i++)
    {
        auto& track = (*tracks)[i];

        if (track.albumArtist.empty() && !track.album.empty())
            albums[{getDirectory(track.ref.path), foldText(track.album)}].push_back(i);
    }

    for (auto& kv : albums)
    {
        auto& indexes = kv.second;
        std::unordered_set<std::string> artists;
        std::map<std::pair<int32_t, int32_t>, std::string> titles;
        std::map<std::string, std::pair<size_t, std::string>> mainArtists;
        size_t count = 0;
        bool isSame = true;

        for (auto i : indexes)
        {
            auto& track = (*tracks)[i];
            artists.insert(foldText(track.artist));

            // Different albums could have the same name, such as "Greatest Hits" in a directory with all of the music
            if (track.trackNumber > 0)
            {
                // The same song in two formats is fine
                auto title = foldText(track.artist + "\n" + track.title);
                auto added = titles.emplace(std::make_pair(track.discNumber, track.trackNumber), title);

                if (!added.second && added.first->second != title)
                    isSame = false;
            }

            if (!track.artist.empty())
            {
                auto name = getMainArtist(track.artist);
                auto& data = mainArtists[foldText(name)];

                if (data.first++ == 0)
                    data.second = name;

                count++;
            }
        }

        if (!isSame || artists.size() < 2)
            continue;

        std::string albumArtist = "Various Artists";

        for (auto& artist : mainArtists)
        {
            if (artist.second.first * 2 > count)
                albumArtist = artist.second.second;
        }

        for (auto i : indexes)
        {
            (*tracks)[i].albumArtist = albumArtist;
            result[i] = true;
        }
    }

    return result;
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
    auto isJoined = joinAlbums(&tracks);

    entries_.reserve(tracks.size());

    for (size_t i = 0; i < tracks.size(); i++)
    {
        auto& track = tracks[i];
        Entry entry;
        entry.isJoined = isJoined[i];

        if (track.albumArtist.empty())
            track.albumArtist = track.artist;

        entry.foldedTitle = foldText(track.title);
        entry.artist = artists_.add(track.artist);
        entry.albumArtist = artists_.add(track.albumArtist);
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
    resolveName(filter.hasLabel, labels_, filter.label, &result.label);

    // Clients do not know about joined albums, and ask for artist of the track
    if (result.artist != NO_NAME && result.album != NO_NAME)
    {
        for (auto& entry : entries_)
        {
            if (entry.isJoined && entry.album == result.album && entry.artist == result.artist)
            {
                result.artist = entry.albumArtist;
                break;
            }
        }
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

    if (filter.artist != NO_NAME && entry.albumArtist != filter.artist && entry.artist != filter.artist)
        return false;

    if (filter.album != NO_NAME && entry.album != filter.album)
        return false;

    if (filter.genre != NO_NAME && !hasId(entry.genres, filter.genre))
        return false;

    if (filter.composer != NO_NAME && !hasId(entry.composers, filter.composer))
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
            addToGroup(entry, entry.albumArtist, NO_NAME, artists_);
            break;

        case LibraryGroupType::GENRES:
            for (auto id : entry.genres)
                addToGroup(entry, id, NO_NAME, genres_);
            break;

        case LibraryGroupType::COMPOSERS:
            for (auto id : entry.composers)
                addToGroup(entry, id, NO_NAME, composers_);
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
