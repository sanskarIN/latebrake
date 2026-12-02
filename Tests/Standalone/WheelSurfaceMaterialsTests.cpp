#include "Vehicles/WheelSurfaceMaterials.h"
#include "Vehicles/DetailedWheelMesh.h"
#include "Vehicles/SweptWheelAlloy.h"
#include <cstdlib>
#include <iostream>
#include <limits>

namespace m=latebrake::wheelmaterials;
namespace w=latebrake::wheelmesh;
void Require(bool condition, const char* message)
{
    if (!condition) { std::cerr<<message<<'\n'; std::exit(EXIT_FAILURE); }
}
int main()
{
    for (unsigned i=0;i<256;++i)
    {
        auto p=m::Find(static_cast<m::Surface>(i));
        Require((p!=nullptr)==(i<m::Palette.size()), "surface enum range");
        if(p) Require(m::Valid(*p), "invalid authored profile");
    }
    for (std::size_t i=0;i<1000;++i)
        Require((m::ForWheelSection(i)!=nullptr)==(i<5), "slot mapping range");
    Require(m::ForWheelSection(std::numeric_limits<std::size_t>::max())==nullptr,"invalid slot");
    static_assert(static_cast<std::size_t>(w::Surface::Rubber)==0);
    static_assert(static_cast<std::size_t>(w::Surface::Alloy)==1);
    static_assert(static_cast<std::size_t>(w::Surface::Rotor)==2);
    static_assert(w::SharpAlloySection==1 && w::SweptMetalSection==3 && w::SweptBandSection==4);
    Require(m::ForWheelSection(w::SweptMetalSection)==m::ForWheelSection(w::SharpAlloySection),
        "rim appearance must remain stable at speed transition");
    const auto rubber=*m::Find(m::Surface::Rubber);
    const auto caliper=*m::Find(m::Surface::Caliper);
    Require(rubber.Metallic==0 && rubber.Roughness>0.8,"rubber must be matte dielectric");
    Require(caliper.Metallic==0 && caliper.R>caliper.G && caliper.R>caliper.B,"caliper painted dielectric");
    Require(m::Find(m::Surface::Rotor)->Metallic==1,"metal rotor");
    const double bad[]={-1,2,std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()};
    for(double n:bad)
    {
        auto p=rubber; p.R=n; Require(!m::Valid(p),"bad R");
        p=rubber; p.G=n; Require(!m::Valid(p),"bad G");
        p=rubber; p.B=n; Require(!m::Valid(p),"bad B");
        p=rubber; p.Metallic=n; Require(!m::Valid(p),"bad metallic");
        p=rubber; p.Roughness=n; Require(!m::Valid(p),"bad roughness");
        p=rubber; p.Specular=n; Require(!m::Valid(p),"bad specular");
    }
    auto p=rubber; p.Roughness=0.039; Require(!m::Valid(p),"roughness floor");
    p.Roughness=0.04; Require(m::Valid(p),"roughness boundary");
    std::cout<<"Wheel surface material policy passed\n";
}
