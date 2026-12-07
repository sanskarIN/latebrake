#include "AI/CyclicFrictionProfileResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
using namespace LateBrake::AIResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=919;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    FrictionSegment s{10,0,10,2,4};
    auto a=SampleFrictionSegment(s,0,40,5);CHECK(a.valid&&Near(a.squaredSpeed,20)&&Near(a.longitudinalMps2,2));
    a=SampleFrictionSegment(s,80,0,5);CHECK(a.valid&&Near(a.squaredSpeed,40)&&Near(a.longitudinalMps2,-4));
    CHECK(!SampleFrictionSegment(s,0,41,5).valid);
    CHECK(!SampleFrictionSegment(s,80,0,11).valid);
    s.curvaturePerM=.1;const double end=100*std::sin(.4);
    a=SampleFrictionSegment(s,0,end,5);CHECK(a.valid&&Near(a.squaredSpeed,100*std::sin(.2))&&Near(a.ellipseUtilization,1));
    a=SampleFrictionSegment(s,100,100,5);CHECK(a.valid&&Near(a.longitudinalMps2,0)&&Near(a.ellipseUtilization,1));
    s.curvaturePerM=1e-200;a=SampleFrictionSegment(s,0,40,5);CHECK(a.valid&&Near(a.squaredSpeed,20)&&Near(a.longitudinalMps2,2));
    double maxDerivativeError=0;
    for(int n=0;n<2000;++n){
        CyclicFrictionRoute<64> r{};r.count=2+static_cast<std::size_t>(U()*63);
        for(std::size_t i=0;i<r.count;++i){r.nodeSpeedCapMps[i]=U()*100;r.segment[i]={1+U()*100,(U()<.2?0:(U()-.5)*.2),.5+U()*15,U()*10,U()*15};}
        const auto profile=CyclicFrictionProfile<64>::Build(r);CHECK(profile.Valid());
        double station=0;
        for(std::size_t i=0;i<r.count;++i){const auto& seg=r.segment[i];const auto j=(i+1)%r.count;
            const auto q0=profile.Plan().squaredSpeed[i],q1=profile.Plan().squaredSpeed[j];
            auto start=profile.Sample(station);CHECK(start.valid&&start.segment==i&&Near(start.squaredSpeed,q0));
            for(int k=1;k<10;++k){const double offset=seg.lengthM*static_cast<double>(k)/10;
                const auto x=profile.Sample(station+offset);CHECK(x.valid&&x.segment==i&&x.ellipseUtilization<=1+1e-8);
                CHECK(x.squaredSpeed>=std::min(q0,q1)&&x.squaredSpeed<=std::max(q0,q1));
                CHECK(Near(x.lateralMps2,seg.curvaturePerM*x.squaredSpeed));
                const auto w=profile.Sample(station+offset-profile.LengthM());CHECK(w.valid&&Near(w.squaredSpeed,x.squaredSpeed));
                // Independent finite difference of q(s): q' = 2*a_long.
                const double eps=seg.lengthM*1e-5;
                const auto l=profile.Sample(station+offset-eps),h=profile.Sample(station+offset+eps);
                CHECK(l.valid&&h.valid);
                const double derivative=(h.squaredSpeed-l.squaredSpeed)/(2*eps);
                const double err=std::abs(derivative-2*x.longitudinalMps2);maxDerivativeError=std::max(maxDerivativeError,err);
                CHECK(Near(derivative,2*x.longitudinalMps2,1e-5));
            }
            station+=seg.lengthM;
        }
        CHECK(profile.Sample(profile.LengthM()).segment==0);
        CHECK(Near(profile.Sample(profile.LengthM()).squaredSpeed,profile.Plan().squaredSpeed[0]));
        CHECK(!profile.Sample(std::numeric_limits<double>::infinity()).valid);
    }
    std::printf("2000 randomized continuous profiles; ellipse and finite-difference checks; max derivative residual %.12g\n",maxDerivativeError);
}
