#include "ReplayStudio/ReplayStudioPreferences.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    StudioPreferences settings;
    assert(ValidStudioPreferences(settings));
    auto encoded=EncodePreferences(settings);
    assert(encoded.receipt.valid&&encoded.receipt.checksumVerified);
    StudioPreferences loaded;
    auto receipt=DecodePreferences(encoded.bytes,loaded);
    assert(receipt.valid&&receipt.checksumVerified);
    assert(loaded.showTrails && loaded.accessibility.captionsEnabled);
    assert(loaded.mapZoom==1.0 && loaded.preferredFocusSlot==0);
    assert(EncodePreferences(loaded).bytes==encoded.bytes);
    encoded.bytes[17]^=0x20;
    assert(!DecodePreferences(encoded.bytes,loaded).valid);
    encoded=EncodePreferences(settings);
    assert(!DecodePreferences(std::span(encoded.bytes).first(10),loaded).valid);
    auto extended=encoded.bytes;extended.push_back(0);
    assert(!DecodePreferences(extended,loaded).valid);
    settings.accessibility.preferredTextScale=1.5;
    settings.mapZoom=4.0;settings.trailSeconds=8.0;
    settings.preferredFocusSlot=5;
    settings.showHeatmap=true;
    settings.allowLocalArchiveExport=true;
    settings.allowRawSampleExport=true;
    encoded=EncodePreferences(settings);
    assert(encoded.receipt.valid);
    receipt=DecodePreferences(encoded.bytes,loaded);
    assert(receipt.valid&&receipt.safetyDefaultsApplied);
    assert(!loaded.allowLocalArchiveExport&&!loaded.allowRawSampleExport);
    assert(loaded.preferredFocusSlot==5&&loaded.mapZoom==4.0);
    StudioPreferenceStore store;
    assert(store.Update(settings));
    assert(store.Revision()==1);
    assert(!store.Read().allowLocalArchiveExport);
    auto onDisk=store.Save();
    StudioPreferenceStore recovered;
    assert(recovered.Restore(onDisk.bytes));
    assert(recovered.Revision()==1);
    assert(recovered.Read().preferredFocusSlot==5);
    settings.mapZoom=-1.0;
    assert(!store.Update(settings));
    settings={};
    settings.preferredFocusSlot=6;
    assert(!ValidStudioPreferences(settings));
    settings={};
    settings.accessibility.preferredPlaybackRate=10.0;
    assert(!EncodePreferences(settings).receipt.valid);
    return 0;
}
