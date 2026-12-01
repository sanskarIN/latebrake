#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioCsv.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <string>
using namespace latebrake::studio;
int main() {
    Timeline original=fixture::MakeTimeline(28);
    auto denied=FormatReplayCsv(original,{});
    assert(!denied.valid);
    CsvWriterPolicy allow{true,true,CsvMaximumDataBytes};
    auto encoded=FormatReplayCsv(original,allow);
    assert(encoded.valid && encoded.frames==28 && encoded.rows==168);
    assert(encoded.csv.substr(0,StudioCsvHeader.size())==StudioCsvHeader);
    Timeline imported;
    auto decoded=ParseReplayCsv(encoded.csv,imported);
    assert(decoded.valid && decoded.frames==28&&decoded.samples==168);
    assert(decoded.isImported&&!decoded.isGameplayAuthoritative&&!decoded.awardsAffected);
    assert(imported.Size()==original.Size());
    assert(imported.First()->sourceFrame==original.First()->sourceFrame);
    assert(imported.Last()->sourceFrame==original.Last()->sourceFrame);
    assert(std::abs(imported.Last()->cars[0].position.x-
        original.Last()->cars[0].position.x)<1e-8);
    assert(FormatReplayCsv(imported,allow).csv==encoded.csv);
    assert(!ParseReplayCsv("",imported).valid);
    assert(imported.Size()==0);
    auto wrong=encoded.csv;
    wrong.replace(0,5,"FRMXX");
    assert(ParseReplayCsv(wrong,imported).error==CsvError::UnsupportedHeader);
    wrong=encoded.csv;
    auto pos=wrong.find("100,5,");
    assert(pos!=std::string::npos);
    wrong.replace(pos,5,"100,0,");
    assert(!ParseReplayCsv(wrong,imported).valid);
    assert(imported.Size()==0);
    wrong=encoded.csv;
    wrong.insert(wrong.find('\n')+1,"999,");
    assert(!ParseReplayCsv(wrong,imported).valid);
    wrong=encoded.csv;
    wrong.insert(wrong.find('\n')+1,"\"ignored\",");
    assert(ParseReplayCsv(wrong,imported).error==CsvError::UnsupportedQuotation);
    wrong=encoded.csv;
    wrong.erase(wrong.find_last_of('\n')-10);
    assert(!ParseReplayCsv(wrong,imported).valid);
    allow.maximumBytes=StudioCsvHeader.size()+10;
    assert(FormatReplayCsv(original,allow).error==CsvError::TooLarge);
    assert(!ParseReplayCsv(encoded.csv.substr(0,110),imported).valid);
    double value=0;
    assert(ParseCsvDouble("1.5e2",value)&&value==150.0);
    assert(!ParseCsvDouble("nan",value));
    assert(!ParseCsvDouble("1,2",value));
    assert(!ParseCsvDouble("1e999",value));
    std::uint64_t i=0;
    assert(ParseCsvInteger("18446744073709551615",i));
    assert(!ParseCsvInteger("18446744073709551616",i));
    assert(!ParseCsvInteger("-1",i));
    assert(!ParseCsvInteger("+1",i));
    return 0;
}
