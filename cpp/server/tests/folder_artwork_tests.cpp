#include "folder_artwork.hpp"

#include <catch2/catch.hpp>

#include <map>
#include <set>

namespace msrv {
namespace folder_artwork_tests {

// Content of files is their own path
class TestSource : public FolderArtworkSource
{
public:
    explicit TestSource(std::vector<std::string> files)
    {
        for (auto& file : files)
        {
            std::string path;

            for (size_t pos = 0; (pos = file.find('/', pos + 1)) != std::string::npos;)
            {
                auto folder = file.substr(0, pos);
                add(path, folder, true);
                path = folder;
            }

            add(path, file, false);
        }
    }

    std::vector<FolderEntry> getEntries(const std::string& path) override
    {
        listed++;
        return entries_[path];
    }

    std::vector<uint8_t> readPicture(const std::string& path) override
    {
        return read(path);
    }

    std::vector<uint8_t> readTrackArtwork(const std::string& path) override
    {
        return read(path);
    }

    std::set<std::string> unusable;
    int listed = 0;

private:
    void add(const std::string& parent, const std::string& path, bool isDirectory)
    {
        if (known_.insert(path).second)
            entries_[parent].push_back({path.substr(path.rfind('/') + 1), path, isDirectory});
    }

    std::vector<uint8_t> read(const std::string& path)
    {
        return unusable.count(path) ? std::vector<uint8_t>() : std::vector<uint8_t>(path.begin(), path.end());
    }

    std::map<std::string, std::vector<FolderEntry>> entries_;
    std::set<std::string> known_;
};

std::string find(TestSource source)
{
    auto data = findFolderArtwork(&source, "m");
    return std::string(data.begin(), data.end());
}

TEST_CASE("folder artwork")
{
    SECTION("names")
    {
        REQUIRE(find(TestSource({"m/a.flac", "m/back.jpg", "m/Folder.JPG", "m/front.png"})) == "m/Folder.JPG");
        REQUIRE(find(TestSource({"m/a.flac", "m/album-front.jpg", "m/back.jpg"})) == "m/album-front.jpg");
        REQUIRE(find(TestSource({"m/a.flac", "m/cover-back.jpg"})) == "m/a.flac");
        REQUIRE(find(TestSource({"m/readme.txt", "m/back.jpg", "m/scan.jpg"})) == "m/scan.jpg");
        REQUIRE(find(TestSource({"m/readme.txt", "m/.cover.jpg"})) == "");
    }

    SECTION("unusable files")
    {
        TestSource source({"m/1.flac", "m/2.flac", "m/3.flac", "m/AlbumArtSmall.jpg", "m/cover.jpg"});
        source.unusable = {"m/cover.jpg", "m/1.flac"};
        REQUIRE(find(source) == "m/2.flac");
        source.unusable.insert("m/2.flac");
        REQUIRE(find(source) == "m/AlbumArtSmall.jpg");
    }

    SECTION("subfolders")
    {
        REQUIRE(find(TestSource({"m/CD1/a.mp3", "m/Artwork/b.jpg"})) == "m/Artwork/b.jpg");
        REQUIRE(find(TestSource({"m/Artist/Album/cover.jpg"})) == "m/Artist/Album/cover.jpg");
        REQUIRE(find(TestSource({"m/a/b/c/cover.jpg"})) == "");
        REQUIRE(find(TestSource({"m/@eaDir/cover.jpg", "m/z/front.jpg"})) == "m/z/front.jpg");
    }

    SECTION("does not take forever")
    {
        std::vector<std::string> files;

        for (int i = 0; i < 20; i++)
            for (int j = 0; j < 20; j++)
                files.push_back("m/" + std::to_string(i) + "/" + std::to_string(j) + "/a.txt");

        TestSource source(files);
        REQUIRE(findFolderArtwork(&source, "m").empty());
        REQUIRE(source.listed <= 13);
    }
}

}
}
