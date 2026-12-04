#include "UI/HudMainDestinationPointer.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
namespace
{
void Check(bool ok,const char* message)
{
    if (!ok) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}
}
int main()
{
    using namespace latebrake;
    const auto grid=CalculateMainDestinationGrid(1280,720,24,74,850,28,1,18,650,false,false);
    Check(grid.Valid,"fixture grid");
    MenuNavigation menu;
    menu.Open();
    auto receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
    Check(receipt.Valid && !RecordMainDestinationPresentation(grid,1280,720,0).Valid,"nonzero revision");
    auto hit=[&](double x,double y,bool local=true,bool suspended=false,double w=1280,double h=720) {
        return HitPresentedMainDestination(receipt,menu.Current(),menu.PresentationRevision(),w,h,local,suspended,x,y);
    };
    for (std::size_t i=0;i<grid.Tiles.size();++i)
    {
        const auto& r=grid.Tiles[i].Background;
        auto got=hit(r.X+r.Width/2,r.Y+r.Height/2);
        Check(got.Consumed && got.Destination==MainDestinationAt(static_cast<int>(i)),"all nine cards select exact category");
        Check(hit(r.X,r.Y).Destination==got.Destination,"left/top inclusive");
        Check(hit(r.X+r.Width,r.Y+r.Height/2).Destination==MenuPage::Closed,"right edge exclusive");
        Check(hit(r.X+r.Width/2,r.Y+r.Height).Destination==MenuPage::Closed,"bottom edge exclusive");
    }
    const auto& r=grid.Tiles[0].Background;
    const double x=r.X+r.Width/2,y=r.Y+r.Height/2;
    Check(!hit(0,0).Consumed,"outside lane delegates to existing dock");
    Check(!hit(std::numeric_limits<double>::quiet_NaN(),y).Consumed,"bad coordinate");
    Check(hit(x,y,false).Consumed && hit(x,y,false).Destination==MenuPage::Closed,"nonlocal blocked");
    Check(hit(x,y,true,true).Destination==MenuPage::Closed,"focus guard blocked");
    Check(hit(x,y,true,false,1281).Consumed && hit(x,y,true,false,1281).Destination==MenuPage::Closed,"resized canvas blocked");
    auto old=hit(x,y);
    Check(menu.BrowseMainDestination(),"browse updates revision");
    Check(hit(x,y).Consumed && hit(x,y).Destination==MenuPage::Closed,"stale focus receipt blocked");
    Check(!menu.OpenPresentedMainDestination(old.Destination,old.Revision),"stale dispatch blocked again");
    receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
    auto fresh=hit(x,y);
    Check(menu.OpenPresentedMainDestination(fresh.Destination,fresh.Revision),"fresh navigation-only dispatch");
    Check(menu.Current()==MenuPage::QuickRace && !menu.OpenPresentedMainDestination(fresh.Destination,fresh.Revision),"repeat cannot activate underlying page");
    menu.Open(); receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
    menu.Close(); menu.Open();
    Check(hit(x,y).Destination==MenuPage::Closed,"close/reopen stale receipt blocked");
    receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
    menu.InvalidatePresentation();
    Check(hit(x,y).Destination==MenuPage::Closed,"focus interruption invalidates receipt");
    for(int v=0;v<256;++v)
    {
        menu.Open();
        const auto p=static_cast<MenuPage>(v);
        Check(menu.OpenPresentedMainDestination(p,menu.PresentationRevision())==(v>=2&&v<=10),"invalid destination rejected");
    }
    menu.Open();receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
    receipt.Grid.Tiles[1].Background=receipt.Grid.Tiles[0].Background;
    Check(hit(x,y).Consumed && hit(x,y).Destination==MenuPage::Closed,"malformed overlapping plan rejected");
    std::mt19937 rng(6543);
    for(int i=0;i<30000;++i)
    {
        menu.Open();
        receipt=RecordMainDestinationPresentation(grid,1280,720,menu.PresentationRevision());
        const int id=static_cast<int>(rng()%MainDestinationCount);
        const auto& b=grid.Tiles[static_cast<std::size_t>(id)].Background;
        const auto cx=b.X+b.Width*.5,cy=b.Y+b.Height*.5;
        auto selected=hit(cx,cy);
        Check(selected.Destination==MainDestinationAt(id),"valid pointer maps exactly");
        if(i%3==0) menu.BrowseMainDestination();
        if(i%3==1) menu.InvalidatePresentation();
        if(i%3!=2)
        {
            Check(hit(cx,cy).Consumed && hit(cx,cy).Destination==MenuPage::Closed,"stale drawn receipt consumed");
            Check(!menu.OpenPresentedMainDestination(selected.Destination,selected.Revision),"stale navigation rejected");
        }
        else
        {
            Check(menu.OpenPresentedMainDestination(selected.Destination,selected.Revision),"fresh click opens category");
            Check(!menu.OpenPresentedMainDestination(selected.Destination,selected.Revision),"duplicate cannot trigger page action");
        }
    }
    std::cout<<"Main destination pointer: 30000 fresh/stale lifecycle cases passed\n";
}
