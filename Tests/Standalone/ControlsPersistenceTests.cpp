#include "Controls/ControlProfileMigration.h"
#include <cstdlib>
#include <iostream>
using namespace latebrake::controls;
static void Check(bool ok,const char* m){if(!ok){std::cerr<<m<<'\n';std::exit(1);}}
int main(){
 auto p=BuildDefaultPersistedProfile();
 Check(p.Valid(),"default valid");
 auto text=SerializeProfile(p); Check(!text.empty(),"serialize");
 auto loaded=ParseProfile(text); Check(loaded.Valid,"parse");
 Check(loaded.Profile.Bindings.Size()==p.Bindings.Size(),"binding size");
 Check(SerializeProfile(loaded.Profile)==text,"deterministic");
 std::cout<<"ControlsPersistence OK\n";
}
