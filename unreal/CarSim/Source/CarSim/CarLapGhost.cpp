#include "CarLapGhost.h"
#include "Algo/BinarySearch.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"

FGhostPoint FGhostPoint::Blend(const FGhostPoint& A,const FGhostPoint& B,float Alpha)
{
    return {FMath::Lerp(A.Distance,B.Distance,Alpha),FMath::Lerp(A.Time,B.Time,Alpha),
        FMath::Lerp(A.Position,B.Position,Alpha),FQuat4f::Slerp(A.Rotation,B.Rotation,Alpha).GetNormalized()};
}

float FGhostLap::TimeAtDistance(float Distance) const
{
    if(Points.IsEmpty())return 0;
    const int32 I=Algo::LowerBoundBy(Points,Distance,&FGhostPoint::Distance);
    if(I==0)return Points[0].Time;
    if(I==Points.Num())return Points.Last().Time;
    const auto& A=Points[I-1];const auto& B=Points[I];
    return FMath::Lerp(A.Time,B.Time,(Distance-A.Distance)/(B.Distance-A.Distance));
}

FGhostPoint FGhostLap::AtTime(float Time) const
{
    if(Points.IsEmpty())return {};
    const int32 I=Algo::LowerBoundBy(Points,Time,&FGhostPoint::Time);
    if(I==0)return Points[0];
    if(I==Points.Num())return Points.Last();
    const auto& A=Points[I-1];const auto& B=Points[I];
    return FGhostPoint::Blend(A,B,(Time-A.Time)/(B.Time-A.Time));
}

namespace
{
constexpr uint32 FileVersion=1;
constexpr int32 MaxPoints=26000;
constexpr int32 PointSize=9*sizeof(float);
constexpr int32 GhostHeaderSize=5*sizeof(uint32);
constexpr int32 CarLapGhostMaxBytes=GhostHeaderSize+MaxPoints*PointSize+sizeof(uint32);

void SerializePoint(FArchive& Ar,FGhostPoint& P)
{
    Ar<<P.Distance<<P.Time<<P.Position.X<<P.Position.Y<<P.Position.Z
      <<P.Rotation.X<<P.Rotation.Y<<P.Rotation.Z<<P.Rotation.W;
}

bool ReadLap(const FString& Path,uint32 Course,uint8 Driver,float Length,FGhostLap& Lap)
{
    auto& Files=IFileManager::Get();
    const int64 Size=Files.FileSize(*Path);
    TArray<uint8> Bytes;
    if(Size<GhostHeaderSize+2*PointSize+4 || Size>CarLapGhostMaxBytes || !FFileHelper::LoadFileToArray(Bytes,*Path) || Bytes.Num()!=Size)return false;
    FMemoryReader Reader(Bytes);
    uint32 Version=0,Route=0,DriverId=0,Count=0,Checksum=0;
    float SavedLength=0;
    Reader<<Version<<Route<<DriverId<<SavedLength<<Count;
    if(Version!=FileVersion || Route!=Course || DriverId!=Driver || SavedLength!=Length || Count<2
        || Count>MaxPoints || Size!=GhostHeaderSize+int64(Count)*PointSize+4)return false;
    Reader.Seek(Size-4);Reader<<Checksum;
    if(Checksum!=FCrc::MemCrc32(Bytes.GetData(),Size-4))return false;
    Reader.Seek(GhostHeaderSize);
    FGhostLap Loaded;
    Loaded.Points.Reserve(Count);
    for(uint32 I=0;I<Count;++I){
        auto& P=Loaded.Points.AddDefaulted_GetRef();
        SerializePoint(Reader,P);
        if(!FMath::IsFinite(P.Distance) || !FMath::IsFinite(P.Time) || P.Position.ContainsNaN() || P.Rotation.ContainsNaN()
            || !P.Rotation.IsNormalized() || P.Distance<0 || P.Distance>Length || P.Time>1200)return false;
        if(I==0){if(P.Distance!=0 || P.Time!=0)return false;}
        else{
            const auto& Prev=Loaded.Points[I-1];
            const float Dt=P.Time-Prev.Time;
            if(Dt<=0 || Dt>.6f || P.Distance<Prev.Distance || P.Distance-Prev.Distance>12000*Dt+150)return false;
        }
    }
    if(Reader.IsError() || Loaded.Points.Last().Distance!=Length || Loaded.Duration()<Length/12000)return false;
    Lap=MoveTemp(Loaded);
    return true;
}

FString LapName(float Seconds)
{
    return FString::Printf(TEXT("lap-%010lld.ghost"),FMath::RoundToInt64(double(Seconds)*1.e6));
}
}

bool FGhostLap::LoadBest(const FString& Directory,uint32 Course,uint8 Driver,float Length)
{
    TArray<FString> Names;
    IFileManager::Get().FindFiles(Names,*(Directory/TEXT("lap-*.ghost")),true,false);
    Names.Sort(); // Fixed-width finish times sort fastest first.
    for(const auto& Name:Names){
        FGhostLap Lap;
        if(ReadLap(Directory/Name,Course,Driver,Length,Lap) && LapName(Lap.Duration())==Name){
            *this=MoveTemp(Lap);return true;
        }
    }
    Points.Reset();return false;
}

bool FGhostLap::SaveBest(const FString& Directory,uint32 Course,uint8 Driver,float Length)
{
    if(!IsSet() || Points.Num()>MaxPoints)return false;
    FGhostLap Disk;
    const bool HaveDisk=Disk.LoadBest(Directory,Course,Driver,Length);
    if(HaveDisk && Disk.Duration()<=Duration()){*this=MoveTemp(Disk);return true;}
    auto& Files=IFileManager::Get();
    if(!Files.MakeDirectory(*Directory,true))return false;
    FBufferArchive Bytes;
    uint32 Version=FileVersion,DriverId=Driver,Count=Points.Num();
    Bytes<<Version<<Course<<DriverId<<Length<<Count;
    for(auto& P:Points)SerializePoint(Bytes,P);
    uint32 Checksum=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());Bytes<<Checksum;
    const FString Destination=Directory/LapName(Duration());
    const FString Temp=Directory/(FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".tmp"));
    if(!FFileHelper::SaveArrayToFile(Bytes,*Temp) || !Files.Move(*Destination,*Temp,true)){
        Files.Delete(*Temp);return false;
    }
    // Independent finishes publish different names; a slower concurrent finish
    // cannot overwrite a quicker one. Only retire the older verified reference.
    if(HaveDisk && LapName(Disk.Duration())!=LapName(Duration()))Files.Delete(*(Directory/LapName(Disk.Duration())));
    return true;
}
