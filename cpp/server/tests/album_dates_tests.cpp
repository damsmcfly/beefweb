#include "album_dates.hpp"

#include <catch2/catch.hpp>

#include <stdexcept>

namespace msrv {
namespace album_dates_tests {

std::vector<LibraryGroup> makeAlbums(int count)
{
    std::vector<LibraryGroup> result(static_cast<size_t>(count));

    for (int i = 0; i < count; i++)
    {
        result[i].firstTrack.path = std::to_string(i);
        result[i].modified = 1000 + i;
    }

    return result;
}

TEST_CASE("album dates")
{
    auto dates = std::make_shared<AlbumDates>();
    std::vector<std::function<void()>> tasks;
    int reads = 0;
    bool shutdown = false;

    auto reader = [&](const std::string& path) -> int64_t {
        if (shutdown)
            throw std::runtime_error("shutdown");

        reads++;
        return path == "1" ? 0 : 5000 + std::stoi(path);
    };

    auto runner = [&](std::function<void()> task) { tasks.push_back(std::move(task)); };

    auto runTasks = [&] {
        for (auto& task : tasks)
            task();
        tasks.clear();
    };

    SECTION("few files are read at once")
    {
        auto albums = makeAlbums(3);
        albums[2].added = 7;

        REQUIRE(dates->resolve(&albums, reader, runner).isReady);
        REQUIRE(tasks.empty());
        REQUIRE(albums[0].added == 5000);
        REQUIRE(albums[1].added == 1001);
        REQUIRE(albums[2].added == 7);
        REQUIRE(reads == 2);

        // Unknown ones are remembered as well
        REQUIRE(dates->resolve(&albums, reader, runner).isReady);
        REQUIRE(reads == 2);
    }

    SECTION("many files are read in background")
    {
        auto albums = makeAlbums(500);
        auto progress = dates->resolve(&albums, reader, runner);

        REQUIRE(!progress.isReady);
        REQUIRE(progress.total == 500);
        REQUIRE(!tasks.empty());
        REQUIRE(albums[0].added == 0);

        // Does not start again
        auto count = tasks.size();
        REQUIRE(!dates->resolve(&albums, reader, runner).isReady);
        REQUIRE(tasks.size() == count);

        runTasks();
        REQUIRE(dates->resolve(&albums, reader, runner).isReady);
        REQUIRE(albums[499].added == 5499);
        REQUIRE(reads == 500);
    }

    SECTION("shutdown")
    {
        auto albums = makeAlbums(500);
        shutdown = true;
        REQUIRE(!dates->resolve(&albums, reader, runner).isReady);
        runTasks();
        REQUIRE(reads == 0);
    }
}

}
}
