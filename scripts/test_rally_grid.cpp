#include "../unreal/CarSim/Source/CarSim/MiniRallyGrid.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <vector>

struct Point { double X,Y; };

// Frozen search from 1413ea9. Keep the original modulo and tie order so
// an indexing or wraparound regression cannot change both sides of the test.
template<class Metric>
int reference(int rows,const Metric& distance)
{
    if(rows<2)return -1;
    const int n=rows-1,stride=16;
    int best=0;
    double limit=1.e12;
    auto visit=[&](int i){
        const double d=distance(i);
        if(d<limit){best=i;limit=d;}
    };
    if(n<stride){
        for(int i=0;i<n;++i)visit(i);
    }else{
        for(int i=0;i<n;i+=stride)visit(i);
        const int nearRow=best;
        for(int i=nearRow-stride;i<=nearRow+stride;++i)visit((i+n)%n);
    }
    return limit<=6.5*6.5 ? best : -1;
}

int main(int argc,char** argv)
{
    using namespace MiniRallyGrid;
    // Approximately one Mini Rally lap. The two legs of this synthetic loop
    // cross at the origin, so proximity along the route alone is insufficient.
    const int n=Steps(930.8);
    std::vector<Point> rows,queries;
    for(int i=0;i<n;++i){
        const double a=6.283185307179586*i/n;
        Point p{145*std::sin(a),70*std::sin(2*a)};
        rows.push_back(p);
        for(double d:{0.,-.82,.82,4.,-5.4,6.5,6.51})
            queries.push_back({p.X+d*std::sin(3*a),p.Y+d*std::cos(3*a)});
    }
    rows.push_back(rows.front());
    for(int i=-32;i<=32;++i)for(double d:{-.000001,0.,.000001})
        queries.push_back({8.*i+d,-8.*i});

    FIndex index;
    index.Build(n+1,[&](int i){return rows.at(i);});
    auto lookup=[&](Point p,bool indexed,int& count){
        auto distance=[&](int i){
            assert(i>=0 && i<n);
            ++count;
            const double x=rows[i].X-p.X,y=rows[i].Y-p.Y;
            return x*x+y*y;
        };
        return indexed ? index.Find(p.X,p.Y,distance) : reference(n+1,distance);
    };
    int before=0,after=0;
    for(const auto& p:queries){
        const int expected=lookup(p,false,before);
        assert(lookup(p,true,after)==expected);
    }
    assert(after<before/3);
    std::printf("%zu lookups: %d -> %d distance evaluations\n",queries.size(),before,after);
    if(argc==2 && std::string_view(argv[1])=="--benchmark"){
        for(bool fast:{false,true}){
            auto start=std::chrono::steady_clock::now();
            int count=0,sum=0;
            for(int repeat=0;repeat<20;++repeat)for(const auto& p:queries)sum+=lookup(p,fast,count);
            const std::chrono::duration<double> elapsed=std::chrono::steady_clock::now()-start;
            std::printf("%s: %.1f ns/query, checksum %d\n",fast?"indexed":"baseline",elapsed.count()*1e9/(20*queries.size()),sum);
        }
    }

    // Equal distances in separate buckets on a crossing. Both legs also
    // have a closer fine sample. The first coarse leg must still win.
    std::vector<Point> crossing(65,{30.,0.});
    crossing[0]={-1.,0.};crossing[32]={1.,0.};
    crossing[63]=crossing[33]={0.,0.};
    index.Build(65,[&](int i){return crossing.at(i);});
    assert(index.Find(0.,0.,[&](int i){return crossing.at(i).X*crossing.at(i).X;})==63);

    // A nonempty bucket can still miss the true coarse winner. At X=0 the
    // +8.5 m candidate is indexed locally while -8.1 m is two buckets away.
    crossing[0]={8.5,0.};crossing[32]={-8.1,0.};
    index.Build(65,[&](int i){return crossing.at(i);});
    assert(index.Find(0.,0.,[&](int i){return crossing.at(i).X*crossing.at(i).X;})==33);

    // Degenerate sizes, partial strides, cutoff and out-of-range coordinates.
    for(int size:{0,1,3,15,16,17,31,32,33,64,65}){
        std::vector<Point> points(size,{50.,0.});
        if(size>2)points[size-2]={0.,0.};
        if(size>17)points[16]={-50.,0.};
        index.Build(size,[&](int i){return points.at(i);});
        for(double x:{-50.,0.,6.5,6.500001,50.,1.e20}){
            auto metric=[&](int i){const double d=x-points.at(i).X;return d*d;};
            assert(index.Find(x,0.,metric)==reference(size,metric));
        }
    }
}
