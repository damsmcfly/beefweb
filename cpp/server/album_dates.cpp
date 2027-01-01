#include "album_dates.hpp"

#include <atomic>

namespace msrv {

namespace {

// Reading so many files is fast enough to do it right away
constexpr size_t MAX_IMMEDIATE = 50;
constexpr int PARALLEL = 4;

}

struct AlbumDates::Job
{
    std::vector<std::string> paths;
    std::atomic<size_t> next{0};
    std::atomic<size_t> done{0};
    std::atomic<int> workers{0};
};

AlbumDates::Progress AlbumDates::resolve(
    std::vector<LibraryGroup>* albums, const FileTimeReader& reader, const TaskRunner& runner)
{
    Progress progress;
    std::shared_ptr<Job> job;
    bool runHere = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!job_)
        {
            auto newJob = std::make_shared<Job>();

            for (auto& album : *albums)
            {
                if (album.added == 0 && fileTimes_.count(album.firstTrack.path) == 0)
                    newJob->paths.push_back(album.firstTrack.path);
            }

            if (!newJob->paths.empty())
            {
                job = newJob;
                runHere = job->paths.size() <= MAX_IMMEDIATE;
                job->workers = runHere ? 1 : PARALLEL;
                job_ = job;
            }
        }
        else
        {
            progress.done = job_->done;
            progress.total = job_->paths.size();
            return progress;
        }
    }

    if (job && !runHere)
    {
        auto self = shared_from_this();

        for (int i = 0; i < PARALLEL; i++)
            runner([self, job, reader] { self->run(job, reader); });

        progress.total = job->paths.size();
        return progress;
    }

    if (job)
        run(job, reader);

    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& album : *albums)
    {
        if (album.added != 0)
            continue;

        auto it = fileTimes_.find(album.firstTrack.path);
        album.added = it != fileTimes_.end() && it->second != 0 ? it->second : album.modified;
    }

    progress.isReady = true;
    return progress;
}

void AlbumDates::run(const std::shared_ptr<Job>& job, const FileTimeReader& reader)
{
    try
    {
        while (true)
        {
            auto i = job->next++;

            if (i >= job->paths.size())
                break;

            auto& path = job->paths[i];
            auto time = reader(path);

            {
                std::lock_guard<std::mutex> lock(mutex_);
                fileTimes_[path] = time;
            }

            job->done++;
        }
    }
    catch (...)
    {
        // Nobody is going to need it
        job->next = job->paths.size();
    }

    if (--job->workers == 0)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        job_.reset();
    }
}

}
