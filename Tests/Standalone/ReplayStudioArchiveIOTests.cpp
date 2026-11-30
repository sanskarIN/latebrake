#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioArchiveIO.h"
#include <cassert>
#include <filesystem>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(20);
    const ArchivePolicy policy{true,true,false,false};
    const auto encoded=EncodeArchive(timeline,policy);
    assert(encoded.receipt.valid);
    auto path=std::filesystem::temp_directory_path()/"replay-studio-archive-file-test.lbrs";
    std::error_code ec;
    std::filesystem::remove(path,ec);
    assert(!SaveArchiveFile(path,encoded.bytes,{}).succeeded);
    auto save=SaveArchiveFile(path,encoded.bytes,policy);
    assert(save.succeeded);
    assert(!save.overwroteExisting);
    assert(!save.transmitted);
    assert(SaveArchiveFile(path,encoded.bytes,policy).status==FileStatus::DestinationExists);
    std::vector<std::uint8_t> read;
    assert(ReadArchiveFile(path,read).succeeded);
    assert(read==encoded.bytes);
    Timeline restored;
    assert(LoadArchiveFile(path,restored).succeeded);
    assert(restored.Size()==20);
    std::filesystem::remove(path,ec);
    assert(ReadArchiveFile(path,read).status==FileStatus::MissingFile);
    assert(!ValidLocalPath("../escape"));
    assert(!ValidLocalPath("a/../escape"));
    assert(ValidLocalPath("local/archive.lbrs"));
    path=std::filesystem::temp_directory_path()/"replay-studio-text-file-test.csv";
    std::filesystem::remove(path,ec);
    assert(!SaveTextFile(path,"hello\n",false).succeeded);
    assert(SaveTextFile(path,"hello\n",true).succeeded);
    assert(SaveTextFile(path,"hello\n",true).status==FileStatus::DestinationExists);
    std::filesystem::remove(path,ec);
}
