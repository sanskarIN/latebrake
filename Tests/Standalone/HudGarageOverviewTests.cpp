#include "UI/HudGarageOverview.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
namespace
{
void Check(bool ok,const char* label)
{
    if (!ok) { std::cerr << label << '\n'; std::exit(EXIT_FAILURE); }
}
}
int main()
{
    using namespace latebrake;
    int snapshots = 0;
    for (int mask = -2; mask <= KnownVehicleMask + 8; ++mask)
        for (int selected = -1; selected <= VehicleCount; ++selected)
            for (int credits : {-1,0,599,600,1199,1200,1800,2500,3400,9000,std::numeric_limits<int>::max()})
            {
                GarageSnapshot raw{credits,mask,selected,0,0};
                GarageState state; state.Load(raw);
                const auto view = ReadGarageOverview(raw);
                Check(view.Valid && view.Equipped == state.SelectedVehicle() && view.NextUnlock == state.NextLockedVehicle(), "read actual normalized state");
                int owned=0, equipped=0, offers=0;
                for (int id=0;id<VehicleCount;++id)
                {
                    const auto& card=view.Cars[static_cast<std::size_t>(id)];
                    Check(card.Id==id && card.Name==GarageState::Definition(id).Name, "stable identity");
                    if (state.Owns(id))
                    {
                        ++owned;
                        Check(card.Status==(id==view.Equipped?GarageOverviewStatus::Equipped:GarageOverviewStatus::Owned), "owned presentation");
                        if (card.Status==GarageOverviewStatus::Equipped) ++equipped;
                    }
                    else if (id==view.NextUnlock)
                    {
                        ++offers;
                        Check(card.NextOfferCost==GarageState::Definition(id).UnlockCost, "next authoritative price");
                        Check(card.NextOfferShort==std::max(0,card.NextOfferCost-state.Credits()), "exact shortfall");
                        Check(card.Status==(state.CanUnlock(id)?GarageOverviewStatus::NextAffordable:GarageOverviewStatus::NextNeedsCredits), "offer state");
                    }
                    else Check(card.Status==GarageOverviewStatus::LaterLocked && card.NextOfferCost==0 && card.NextOfferShort==0, "no non-next Q offer");
                    if (id!=view.NextUnlock) Check(card.NextOfferCost==0, "owned and later cars advertise no Q purchase");
                    Check(GarageOverviewStatusText(card.Status)[0]!='\0', "status label");
                }
                Check(owned==view.OwnedCount && equipped==1 && offers==(view.NextUnlock<0?0:1), "aggregate counts");
                ++snapshots;
            }
    const auto layout=CalculateGarageOverviewLayout(1280,720,24,74,850,28,1,19,650,false,false);
    Check(layout.Valid && layout.Columns==3, "desktop garage visible");
    Check(!CalculateGarageOverviewLayout(1280,720,24,74,850,28,1,10,650,false,false).Valid,"protect detail rows");
    Check(!CalculateGarageOverviewLayout(1280,720,24,74,850,28,1,19,650,true,false).Valid,"touch fallback");
    Check(!CalculateGarageOverviewLayout(1280,720,24,74,850,28,1,19,650,false,true).Valid,"compact fallback");
    const auto measure=[](std::size_t,std::size_t field,double s) { return HudTimingExtent{(field==2?92.0:70.0)*s,12*s}; };
    Check(MeasureGarageOverview(layout,1,measure).Valid,"all text measured");
    Check(!MeasureGarageOverview(layout,1,[](std::size_t i,std::size_t field,double s) {
        return HudTimingExtent{i==5&&field==2?1e6:70*s,12*s}; }).Valid,"unreadable last card causes full fallback");
    auto invalid=layout; invalid.Tiles[0].Hint=invalid.Tiles[0].Title;
    Check(!ValidGarageOverviewLayout(invalid),"overlap rejected");
    Check(!BuildGarageOverviewSchematic(layout.Tiles[0].Schematic, std::numeric_limits<double>::quiet_NaN(),1).Valid,"nonfinite shape rejected");
    std::mt19937 rng(78263);
    std::uniform_real_distribution<double> wd(900,3840),hd(600,2160),sd(.6,1.2),rd(.2,.9);
    int accepted=0;
    for (int n=0;n<30000;++n)
    {
        const double w=wd(rng),h=hd(rng),s=sd(rng),x=24*s,y=74*s,step=28*s,overflow=h-70*s,safe=(w-x)*rd(rng);
        const int rows=std::min(90,std::max(0,static_cast<int>((overflow-y)/step)));
        const auto plan=CalculateGarageOverviewLayout(w,h,x,y,safe,step,s,rows,overflow,false,false);
        if (!plan.Valid) continue;
        ++accepted;
        Check(ValidGarageOverviewLayout(plan),"valid plan invariant");
        Check(rows-plan.ReservedRows>=GarageOverviewMinimumDetailRows,"detail budget reserved");
        Check(plan.NextY+(GarageOverviewMinimumDetailRows+.25)*step<=overflow,"warning region protected");
        Check(plan.Lane.X+plan.Lane.Width<=x+safe+1e-9,"no dock overlap");
        for (std::size_t i=0;i<plan.Tiles.size();++i)
        {
            const auto spec=GarageState::Definition(static_cast<int>(i));
            const auto& tile=plan.Tiles[i];
            const auto schematic=BuildGarageOverviewSchematic(tile.Schematic,spec.CabinLength,spec.CabinHeight);
            Check(schematic.Valid,"all six original profiles render contained schematic");
            for(const auto& r:{schematic.Body,schematic.Cabin,schematic.FrontWheel,schematic.RearWheel})
                Check(ContainsHudTimingRect(tile.Schematic,r),"schematic containment");
        }
    }
    Check(accepted>10000,"random coverage");
    std::cout<<"Garage overview: "<<snapshots<<" ownership snapshots and 30000 geometry cases ("<<accepted<<" valid) passed\n";
}
