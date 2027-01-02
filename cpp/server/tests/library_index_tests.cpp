#include "library_index.hpp"

#include <catch2/catch.hpp>

namespace msrv {
namespace library_index_tests {

LibraryTrack makeTrack(
    const char* path, const char* title, const char* artist, const char* album, const char* date, int track,
    std::vector<std::string> genres = {}, const char* albumArtist = "", int disc = 0)
{
    LibraryTrack result;
    result.ref.path = path;
    result.title = title;
    result.artist = artist;
    result.albumArtist = albumArtist;
    result.album = album;
    result.date = date;
    result.trackNumber = track;
    result.discNumber = disc;
    result.genres = std::move(genres);
    result.duration = 60;
    return result;
}

std::vector<LibraryTrack> makeTracks()
{
    return {
        makeTrack("w1", "These Important Years", "Hüsker Dü", "Warehouse", "1987", 1, {"Punk", "Rock"}),
        makeTrack("z2", "Broken Home, Broken Heart", "Hüsker Dü", "Zen Arcade", "1984", 2, {"Punk"}),
        makeTrack("z1", "Something I Learned Today", "HÜSKER DÜ", "Zen Arcade", "1984", 1, {"punk"}),
        makeTrack("z3", "Whatever", "Hüsker Dü", "Zen Arcade", "1984", 1, {"Punk"}, "", 2),
        makeTrack("c1", "First", "Éric", "Compilation", "2001", 1, {}, "Various Artists"),
        makeTrack("c2", "Second", "Hüsker Dü", "Compilation", "2001", 2, {}, "Various Artists"),
        makeTrack("x", "Loose", "Éric", "", "", 0),
        makeTrack("g1", "One", "ABBA", "Greatest Hits", "1976", 1, {"Pop"}),
        makeTrack("g2", "One", "Queen", "Greatest Hits", "1981", 1, {"Rock"}),
    };
}

std::vector<std::string> paths(const std::vector<const LibraryTrack*>& tracks)
{
    std::vector<std::string> result;
    for (auto track : tracks)
        result.push_back(track->ref.path);
    return result;
}

std::vector<std::string> names(const std::vector<LibraryGroup>& groups)
{
    std::vector<std::string> result;
    for (auto& group : groups)
        result.push_back(group.name);
    return result;
}

using Strings = std::vector<std::string>;

TEST_CASE("albums without album artist")
{
    auto albums = [](std::vector<LibraryTrack> tracks) {
        Strings result;
        LibraryIndex index(std::move(tracks));
        for (auto& album : index.getGroups(LibraryGroupType::ALBUMS, LibraryFilter()))
            result.push_back(album.name + " / " + album.artist + " / " + album.date + " / " + std::to_string(album.trackCount));
        return result;
    };

    std::vector<LibraryTrack> mix = {
        makeTrack("file://D:\\Mix\\1.mp3", "a", "ABBA", "Mix", "1976", 1),
        makeTrack("file://D:\\Mix\\2.mp3", "b", "Queen", "Mix", "1975", 2),
        makeTrack("file://D:\\Mix\\3.mp3", "c", "Muse", "mix", "2003", 3),
    };

    SECTION("compilation")
    {
        REQUIRE(albums(mix) == Strings({"Mix / Various Artists / 1975 / 3"}));

        LibraryIndex index(mix);
        LibraryFilter filter;
        filter.hasArtist = true;
        filter.artist = "Queen";
        REQUIRE(index.getTracks(filter).size() == 1);
        REQUIRE(index.getGroups(LibraryGroupType::ALBUMS, filter).size() == 1);
        filter.hasAlbum = true;
        filter.album = "Mix";
        REQUIRE(index.getTracks(filter).size() == 3);
        REQUIRE(index.getGroups(LibraryGroupType::ARTISTS, LibraryFilter())[0].albumCount == 1);
    }

    SECTION("guests")
    {
        REQUIRE(albums({
            makeTrack("D/1", "a", "Little Feat", "X", "2000", 1),
            makeTrack("D/2", "b", "Little Feat feat. Somebody", "X", "2000", 2),
            makeTrack("D/3", "c", "Little Feat (feat. Else)", "X", "2000", 3),
        }) == Strings({"X / Little Feat / 2000 / 3"}));
    }

    SECTION("different albums")
    {
        REQUIRE(albums({
            makeTrack("D/1", "a", "ABBA", "Hits", "1976", 1),
            makeTrack("D/2", "b", "Queen", "Hits", "1981", 1),
        }).size() == 2);

        REQUIRE(albums({
            makeTrack("D/1", "a", "ABBA", "Hits", "1976", 1),
            makeTrack("E/2", "b", "Queen", "Hits", "1981", 2),
        }).size() == 2);
    }

    SECTION("dates of tracks do not tear albums apart")
    {
        LibraryIndex index({
            makeTrack("1", "a", "A", "One", "1970", 1, {}, "V"),
            makeTrack("2", "b", "B", "One", "1990", 2, {}, "V"),
            makeTrack("3", "c", "C", "Two", "1980", 1, {}, "V"),
            makeTrack("4", "d", "D", "Two", "1960", 2, {}, "V"),
        });
        REQUIRE(paths(index.getTracks(LibraryFilter())) == Strings({"3", "4", "1", "2"}));
        REQUIRE(index.getGroups(LibraryGroupType::ARTISTS, LibraryFilter())[0].albumCount == 2);
    }
}

TEST_CASE("album artists which differ")
{
    auto make = [](const char* path, int track, const char* artist, const char* albumArtist, const char* album = "X") {
        auto result = makeTrack(path, path, artist, album, "2000", track, {}, albumArtist);
        result.artists = {artist};
        if (*albumArtist)
            result.albumArtists = {albumArtist};
        return result;
    };

    auto albums = [](std::vector<LibraryTrack> tracks) {
        Strings result;
        LibraryIndex index(std::move(tracks));
        for (auto& album : index.getGroups(LibraryGroupType::ALBUMS, LibraryFilter()))
            result.push_back(album.name + " / " + album.artist + " / " + std::to_string(album.trackCount));
        return result;
    };

    SECTION("credits")
    {
        std::vector<LibraryTrack> tracks = {
            make("R\\M\\Disc 1\\a", 1, "Mahler", "Conductor A, Engineer B"),
            make("R\\M\\Disc 1\\b", 2, "Mahler", "Conductor A"),
            make("R\\M\\Disc 2\\c", 1, "Mahler", "Conductor A, Tape C"),
        };
        REQUIRE(albums(tracks) == Strings({"X / Mahler / 3"}));

        LibraryIndex index(tracks);
        REQUIRE(paths(index.getTracks(LibraryFilter())) == Strings({"R\\M\\Disc 1\\a", "R\\M\\Disc 1\\b", "R\\M\\Disc 2\\c"}));
        LibraryFilter filter;
        filter.hasArtist = filter.hasAlbum = true;
        filter.artist = "conductor a, tape c";
        filter.album = "X";
        REQUIRE(index.getTracks(filter).size() == 3);
    }

    SECTION("spelling")
    {
        REQUIRE(albums({
            make("M/a", 1, "The Beatles", "The Beatles"), make("M/b", 2, "The Beatles", "The Beatles"),
            make("M/c", 3, "Beatles", "Beatles"), make("M/d", 4, "The Beatles", ""),
        }) == Strings({"X / The Beatles / 4"}));
        REQUIRE(albums({make("M/a", 1, "A", "Various"), make("M/b", 2, "B", ""), make("M/c", 3, "C", "Various")})
            == Strings({"X / Various / 3"}));
    }

    SECTION("different albums")
    {
        REQUIRE(albums({
            make("M/a", 1, "ABBA", "ABBA"), make("M/b", 2, "Queen", "Queen"),
            make("M/c", 1, "C", "C", "Other"), make("M/d", 2, "D", "D", "Another"),
        }).size() == 4);
        REQUIRE(albums({make("M/a", 1, "ABBA", "ABBA"), make("M/b", 1, "Queen", "Queen")}).size() == 2);
        REQUIRE(albums({make("M/Live/a", 1, "ABBA", "ABBA"), make("M/Cds/b", 2, "Queen", "Queen")}).size() == 2);
    }
}

TEST_CASE("several artists")
{
    std::vector<LibraryTrack> tracks = {
        makeTrack("a", "One", "Eric Right, BKRSCLB", "Arm", "2020", 1),
        makeTrack("b", "Two", "Eric Right, BKRSCLB", "Arm", "2020", 2),
        makeTrack("D/c", "Three", "Eric Right", "Solo", "2021", 1),
        makeTrack("E/d", "Four", "Earth, Wind & Fire", "Fire", "1970", 1),
    };
    tracks[0].artists = tracks[1].artists = {"Eric Right", "BKRSCLB"};
    tracks[2].artists = {"Eric Right"};
    tracks[3].artists = {"Earth, Wind & Fire"};
    tracks[0].styles = {"Bebop", "Choral"};
    tracks[2].styles = {"bebop"};

    LibraryIndex index(tracks);
    LibraryFilter filter;
    auto artists = index.getGroups(LibraryGroupType::ARTISTS, filter);
    REQUIRE(names(artists) == Strings({"BKRSCLB", "Earth, Wind & Fire", "Eric Right"}));
    REQUIRE(artists[0].trackCount == 2);
    REQUIRE(artists[0].albumCount == 1);
    REQUIRE(artists[2].trackCount == 3);
    REQUIRE(artists[2].albumCount == 2);

    auto albums = index.getGroups(LibraryGroupType::ALBUMS, filter);
    REQUIRE(names(albums) == Strings({"Arm", "Fire", "Solo"}));
    REQUIRE(albums[0].artist == "Eric Right, BKRSCLB");

    auto styles = index.getGroups(LibraryGroupType::STYLES, filter);
    REQUIRE(names(styles) == Strings({"Bebop", "Choral"}));
    REQUIRE(styles[0].trackCount == 2);

    filter.hasArtist = true;
    filter.artist = "bkrsclb";
    REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Arm"}));
    filter.artist = "Eric Right, BKRSCLB";
    REQUIRE(index.getTracks(filter).size() == 2);

    LibraryFilter styleFilter;
    styleFilter.hasStyle = true;
    styleFilter.style = "Bebop";
    REQUIRE(index.getTracks(styleFilter).size() == 2);
}

TEST_CASE("several artists in album artist")
{
    std::vector<LibraryTrack> tracks = {
        makeTrack("a/1", "One", "Eric Right, BKRSCLB", "Arm", "2022", 1, {}, "BKRSCLB & Eric Right"),
        makeTrack("a/2", "Two", "BKRSCLB", "Arm", "2022", 2, {}, "BKRSCLB & Eric Right"),
        makeTrack("b/1", "Three", "BKRSCLB", "Get Baked", "2022", 1, {}, "BKRSCLB"),
        makeTrack("c/1", "Four", "Eric B. & Rakim", "Paid", "1987", 1, {}, "Eric B. & Rakim"),
        makeTrack("d/1", "Five", "Air, Beck", "Hits", "2001", 1, {}, "Fairground & Beck"),
    };
    for (auto& track : tracks)
    {
        track.artists = {track.artist};
        track.albumArtists = {track.albumArtist};
    }
    tracks[0].artists = {"Eric Right", "BKRSCLB"};
    tracks[4].artists = {"Air", "Beck"};

    LibraryIndex index(tracks);
    LibraryFilter filter;
    auto artists = index.getGroups(LibraryGroupType::ARTISTS, filter);
    REQUIRE(names(artists) == Strings({"BKRSCLB", "Eric B. & Rakim", "Eric Right", "Fairground & Beck"}));
    REQUIRE(artists[0].albumCount == 2);
    REQUIRE(artists[0].trackCount == 3);
    REQUIRE(artists[2].trackCount == 2);

    auto albums = index.getGroups(LibraryGroupType::ALBUMS, filter);
    REQUIRE(albums[0].artist == "BKRSCLB & Eric Right");
    REQUIRE(albums[0].trackCount == 2);

    filter.hasArtist = true;
    filter.artist = "Eric Right";
    REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Arm"}));
    REQUIRE(index.getTracks(filter).size() == 2);
    filter.artist = "BKRSCLB & Eric Right";
    REQUIRE(index.getTracks(filter).size() == 2);
}

TEST_CASE("library dates")
{
    REQUIRE(parseLocalTime("") == 0);
    REQUIRE(parseLocalTime("?") == 0);
    REQUIRE(parseLocalTime("2024-05") == 0);
    REQUIRE(parseLocalTime("2024-05-02 10:00:30") - parseLocalTime("2024-05-01 09:00:00") == 25 * 3600 + 30);

    auto tracks = makeTracks();
    tracks[1].added = 20;
    tracks[2].added = 10;
    tracks[2].modified = 5;

    LibraryIndex index(std::move(tracks));
    LibraryFilter filter;
    filter.hasAlbum = true;
    filter.album = "zen arcade";

    auto albums = index.getGroups(LibraryGroupType::ALBUMS, filter);

    REQUIRE(albums.size() == 1);
    REQUIRE(albums[0].firstTrack.path == "z1");
    REQUIRE(albums[0].added == 20);
    REQUIRE(albums[0].modified == 5);
}

TEST_CASE("library index")
{
    LibraryIndex index(makeTracks());
    LibraryFilter filter;

    SECTION("fold text")
    {
        REQUIRE(foldText("Hüsker DÜ") == "husker du");
        REQUIRE(foldText("Æon Œuvre Straße Łódź Čechomor Ÿ") == "aeon oeuvre strasse lodz cechomor y");
        REQUIRE(foldText("e\xCC\x81") == "e");
        REQUIRE(foldText("ЁЖ Ωμ 東京") == "ёж ωμ 東京");
        REQUIRE(foldText("a\xFF\xC3") == "a\xFF\xC3");
    }

    SECTION("albums")
    {
        auto albums = index.getGroups(LibraryGroupType::ALBUMS, filter);
        REQUIRE(names(albums) == Strings({"Compilation", "Greatest Hits", "Greatest Hits", "Warehouse", "Zen Arcade"}));
        REQUIRE(albums[0].artist == "Various Artists");
        REQUIRE(albums[1].artist == "ABBA");
        REQUIRE(albums[2].artist == "Queen");
        REQUIRE(albums[4].trackCount == 3);
        REQUIRE(albums[4].date == "1984");
        REQUIRE(albums[4].duration == 180);
        REQUIRE(albums[4].firstTrack.path == "z1");
    }

    SECTION("artists")
    {
        auto artists = index.getGroups(LibraryGroupType::ARTISTS, filter);
        REQUIRE(names(artists).size() == 5);
        REQUIRE(artists[0].name == "ABBA");
        REQUIRE(artists[1].name == "Éric");
        REQUIRE(artists[1].albumCount == 0);
        REQUIRE(foldText(artists[2].name) == "husker du");
        REQUIRE(artists[2].albumCount == 2);
        REQUIRE(artists[2].trackCount == 4);
    }

    SECTION("genres and composers")
    {
        auto genres = index.getGroups(LibraryGroupType::GENRES, filter);
        REQUIRE(names(genres) == Strings({"Pop", "Punk", "Rock"}));
        REQUIRE(genres[1].trackCount == 4);
        REQUIRE(genres[1].albumCount == 2);
        REQUIRE(index.getGroups(LibraryGroupType::COMPOSERS, filter).empty());
    }

    SECTION("labels")
    {
        REQUIRE(index.getGroups(LibraryGroupType::LABELS, filter).empty());

        auto tracks = makeTracks();
        tracks[0].labels = {"Warner Bros."};
        tracks[1].labels = {"SST", "sst"};
        tracks[2].labels = {"SST"};
        tracks[8].labels = {"EMI", "Elektra"};
        LibraryIndex labeled(std::move(tracks));

        auto labels = labeled.getGroups(LibraryGroupType::LABELS, filter);
        REQUIRE(names(labels) == Strings({"Elektra", "EMI", "SST", "Warner Bros."}));
        REQUIRE(labels[2].trackCount == 2);
        REQUIRE(labels[2].albumCount == 1);

        filter.hasLabel = true;
        filter.label = "sst";
        REQUIRE(names(labeled.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Zen Arcade"}));
        REQUIRE(paths(labeled.getTracks(filter)) == Strings({"z1", "z2"}));

        filter.label = "Unknown";
        REQUIRE(labeled.getTracks(filter).empty());
    }

    SECTION("search of the player")
    {
        // Words work even if the player finds nothing
        filter.search = "zen";
        REQUIRE(paths(index.getTracks(filter)) == Strings({"z1", "z2", "z3"}));
        REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Zen Arcade"}));

        // Found by other tags
        filter.search = "%date% IS 1984";
        REQUIRE(index.getTracks(filter).empty());

        LibraryItemRef ref;
        ref.path = "z2";
        filter.found.push_back(ref);
        ref.path = "unknown";
        filter.found.push_back(ref);
        REQUIRE(paths(index.getTracks(filter)) == Strings({"z2"}));
        REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Zen Arcade"}));

        // Together with other conditions
        filter.hasAlbum = true;
        filter.album = "Something else";
        REQUIRE(index.getTracks(filter).empty());
    }

    SECTION("tracks of an album")
    {
        filter.hasArtist = filter.hasAlbum = true;
        filter.artist = "Hüsker Dü";
        filter.album = "Zen Arcade";
        REQUIRE(paths(index.getTracks(filter)) == Strings({"z1", "z2", "z3"}));

        filter.album = "Unknown";
        REQUIRE(index.getTracks(filter).empty());
    }

    SECTION("artist includes compilations, albums in chronological order")
    {
        filter.hasArtist = true;
        filter.artist = "husker du";
        REQUIRE(paths(index.getTracks(filter)) == Strings({"z1", "z2", "z3", "w1", "c2"}));
        REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Compilation", "Warehouse", "Zen Arcade"}));
    }

    SECTION("artists of a genre")
    {
        filter.hasGenre = true;
        filter.genre = "Rock";
        REQUIRE(index.getGroups(LibraryGroupType::ARTISTS, filter).size() == 2);
    }

    SECTION("search")
    {
        filter.query = "  husker BROKEN ";
        REQUIRE(paths(index.getTracks(filter)) == Strings({"z2"}));

        filter.query = "zen";
        REQUIRE(names(index.getGroups(LibraryGroupType::ALBUMS, filter)) == Strings({"Zen Arcade"}));
        REQUIRE(index.getGroups(LibraryGroupType::ARTISTS, filter).empty());

        filter.query = "queen hits";
        REQUIRE(index.getGroups(LibraryGroupType::ALBUMS, filter).size() == 1);

        filter.query = "nothing like this";
        REQUIRE(index.getTracks(filter).empty());
    }

    SECTION("single track")
    {
        filter.hasRef = true;
        filter.ref.path = "g2";
        REQUIRE(paths(index.getTracks(filter)) == Strings({"g2"}));
        filter.ref.subsong = 1;
        REQUIRE(index.getTracks(filter).empty());
        REQUIRE(index.find(filter.ref) == nullptr);
    }
}

}
}
