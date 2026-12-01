#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSessionLibrary.h"
#include <cassert>
#include <memory>
#include <vector>
using namespace latebrake::studio;
int main() {
    const auto original=fixture::MakeTimeline(30);
    ArchivePolicy allow{true,true,false,false};
    auto encoded=EncodeArchive(original,allow);
    assert(encoded.receipt.valid);
    auto library=std::make_unique<SessionLibrary>();
    assert(library->Size()==0);
    assert(!library->History().valid);
    auto first=library->Import(encoded.bytes);
    assert(first.accepted&&first.status==LibraryStatus::Added);
    assert(library->Size()==1);
    assert(library->Selected()->Imported());
    assert(!library->At(0)->officialRecord);
    assert(!library->Import(encoded.bytes).accepted);
    assert(library->Import(encoded.bytes).status==LibraryStatus::Duplicate);
    assert(!library->Import({}).accepted);
    auto invalid=encoded.bytes;
    invalid[30]^=0x8;
    assert(library->Import(invalid).status==LibraryStatus::InvalidArchive);
    std::vector<std::uint64_t> keys{first.key};
    for(std::uint64_t attempt=100;attempt<107;++attempt) {
        Timeline different;
        for(int frame=0;frame<30;++frame) {
            auto f=fixture::MakeFrame(static_cast<std::uint64_t>(frame+1),
                0.05*(frame+1));
            f.attempt=attempt;
            for(auto& car:f.cars)car.actor+=attempt;
            assert(different.Record(f).accepted);
        }
        encoded=EncodeArchive(different,allow);
        assert(encoded.receipt.valid);
        auto receipt=library->Import(encoded.bytes);
        assert(receipt.accepted);
        keys.push_back(receipt.key);
    }
    assert(library->Size()==MaximumLibrarySessions);
    assert(library->History().valid);
    assert(library->History().count==MaximumLibrarySessions);
    assert(library->Compare(keys[0],keys[1]).valid);
    assert(!library->Compare(keys[0],keys[0]).valid);
    assert(!library->Select(20));
    assert(library->Select(0));
    Timeline extra;
    for(int i=0;i<30;++i) {
        auto f=fixture::MakeFrame(i+1,0.05*(i+1));
        f.attempt=300;
        assert(extra.Record(f).accepted);
    }
    encoded=EncodeArchive(extra,allow);
    assert(library->Import(encoded.bytes).status==LibraryStatus::EvictionRequired);
    auto ninth=library->Import(encoded.bytes,true);
    assert(ninth.accepted&&ninth.evicted);
    assert(library->Size()==MaximumLibrarySessions);
    assert(!library->Remove(keys[0]));
    assert(library->Remove(keys[1]));
    assert(library->Size()==MaximumLibrarySessions-1);
    assert(library->At(0)->key==keys[2]);
    assert(library->Remove(ninth.key));
    assert(!library->Remove(999999));
    library->Reset();
    assert(library->Size()==0);
    assert(!library->Selected());
    return 0;
}
