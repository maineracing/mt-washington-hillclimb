#include "../unreal/CarSim/Source/CarSim/MiniRallyPrints.h"
#include <cassert>

int main()
{
    using Grid=FMiniRallyPrints;
    constexpr int C=Grid::Center;
    Grid roll, skid, soil, light;
    roll.Stamp(0,0,.28,0,1,true);
    for(auto v:roll.Ink)assert(v==0);
    roll.Stamp(0,0,.28,1,0,false);
    skid.Stamp(0,0,.28,1,1,false);
    soil.Stamp(0,0,.28,1,0,true);
    light.Stamp(0,0,.28,.25f,0,false);
    const auto first=roll.Ink[C];
    assert(first>light.Ink[C] && soil.Ink[C]>first && skid.Ink[C]>first);
    assert(roll.Ink[C+3]>0 && roll.Ink[C+5]==0 && skid.Ink[C+5]>0);
    roll.Stamp(0,0,.28,1,0,false);
    assert(roll.Ink[C]>first);
    for(int i=0;i<250;++i){
        const auto prev=roll.Ink[C];
        roll.Stamp(0,0,.28,1.8f,1,true);
        assert(roll.Ink[C]>=prev);
    }
    assert(roll.Ink[C]==255 && roll.Ink[C-6]==0);
    // A sideways slide covers the space between contacts in either direction.
    Grid left, right;
    left.Stamp(2,1,.28,1,1,false);
    right.Stamp(1,2,.28,1,1,false);
    for(int i=0;i<Grid::Count;++i){
        assert(left.Ink[i]==right.Ink[i]);
        if(Grid::Lateral(i)>=1 && Grid::Lateral(i)<=2)assert(left.Ink[i]>0);
    }
    assert(right.Ink[C]==0 && right.Ink[C+56]==0);
    right.Stamp(-6,-5.4,.28,1,1,true);
    right.Stamp(5.4,6,.28,1,1,true);
    assert(right.Ink[0] && right.Ink[Grid::Count-1] && right.Ink[C]==0);
    right={};
    for(auto v:right.Ink)assert(v==0);

    auto mass=[](const Grid& row){
        double total=0;
        for(float v:row.Loose){
            assert(v>=0.f && v<=4.00001f);
            total+=v;
        }
        return total;
    };
    Grid road, clay, sliding;
    road.Stamp(0,0,.28,1,0,false);
    clay.Stamp(0,0,.28,1,0,true);
    sliding.Stamp(0,0,.28,1,1,false);
    const float cut=road.Loose[C], bank=road.Loose[C+6];
    assert(sliding.Loose[C]<cut && cut<clay.Loose[C] && clay.Loose[C]<1.f);
    assert(bank>1.f && road.Loose[C-6]==bank && road.Loose[C+10]==1.f);
    for(int i=0;i<9;i++)road.Stamp(0,0,.28,1,0,false);
    assert(road.Loose[C]<cut && road.Loose[C+6]>bank);
    const float banked=road.Loose[C+6];
    road.Stamp(.24,.24,.28,1,1,false);
    assert(road.Loose[C+6]<banked);
    for(int i=0;i<500;++i){
        const double y=5.45*std::sin(i*.43);
        road.Stamp(y,y+.35,.28,1.8f,1,false);
        assert(std::abs(mass(road)-Grid::Count)<.001);
    }
    road={};
    for(float v:road.Loose)assert(v==1.f);
}
