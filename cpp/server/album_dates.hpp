#pragma once

#include "library_index.hpp"

#include <functional>
#include <memory>
#include <mutex>

namespace msrv {

// Finds out when albums were added to the library. If the player does not know that,
// creation time of the first track is used. It is not stored anywhere, so reading it takes a while
// and is done in background.
class AlbumDates : public std::enable_shared_from_this<AlbumDates>
{
public:
    // Returns zero if time is not known. Throws if the player is shutting down.
    using FileTimeReader = std::function<int64_t(const std::string& path)>;
    using TaskRunner = std::function<void(std::function<void()>)>;

    struct Progress
    {
        bool isReady = false;
        size_t done = 0;
        size_t total = 0;
    };

    AlbumDates() = default;
    AlbumDates(const AlbumDates&) = delete;
    AlbumDates& operator=(const AlbumDates&) = delete;

    // Sets LibraryGroup::added if everything is known. Could be called from any thread.
    Progress resolve(std::vector<LibraryGroup>* albums, const FileTimeReader& reader, const TaskRunner& runner);

private:
    struct Job;

    void run(const std::shared_ptr<Job>& job, const FileTimeReader& reader);

    std::mutex mutex_;
    std::unordered_map<std::string, int64_t> fileTimes_;
    std::shared_ptr<Job> job_;
};

}
