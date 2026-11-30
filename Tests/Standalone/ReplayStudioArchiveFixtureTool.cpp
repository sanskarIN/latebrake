#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioArchiveIO.h"
#include <filesystem>
#include <iostream>
using namespace latebrake::studio;
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto timeline=fixture::MakeTimeline(40);
    const ArchivePolicy policy{true,true,false,false};
    const auto encoded=EncodeArchive(timeline,policy);
    if(!encoded.receipt.valid)return 3;
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(argv[1]),ec);
    const auto saved=SaveArchiveFile(argv[1],encoded.bytes,policy);
    if(!saved.succeeded) {
        std::cerr<<FileStatusName(saved.status)<<'\n';
        return 4;
    }
    return 0;
}
