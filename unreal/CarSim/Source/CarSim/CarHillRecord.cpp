#include "CarHillClimb.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"

namespace
{
uint32 RouteKey(const ACarHillCourse& Course)
{
    uint32 Key = FCrc::MemCrc32(&Course.DistanceM, sizeof(double));
    Key = FCrc::MemCrc32(Course.Road.GetData(), Course.Road.Num()*sizeof(FVector), Key);
    return FCrc::MemCrc32(Course.SplitStations.GetData(), Course.SplitStations.Num()*sizeof(double), Key);
}
}

bool FHillRecord::Valid(const ACarHillCourse& Course) const
{
    if (Times.Num()!=Course.SplitStations.Num()+1 || Course.SplitStations.IsEmpty()) return false;
    double Previous=0.;
    for (double T : Times) {
        if (!FMath::IsFinite(T) || T<=Previous || T>86400.) return false;
        Previous=T;
    }
    return true;
}

bool FHillRecord::Load(const ACarHillCourse& Course, const FString& Path)
{
    Times.Reset();
    // A fixed-size payload avoids allocating arrays from unchecked save data.
    const int64 Size = 3*sizeof(uint32)+(Course.SplitStations.Num()+1)*sizeof(double);
    TArray<uint8> Bytes;
    if (IFileManager::Get().FileSize(*Path)!=Size || !FFileHelper::LoadFileToArray(Bytes,*Path)
        || Bytes.Num()!=Size) return false;
    FMemoryReader Reader(Bytes);
    uint32 Version=0, Route=0, Checksum=0;
    Reader << Version << Route;
    if (Version!=1 || Route!=RouteKey(Course)) return false;
    FHillRecord Record;
    Record.Times.SetNum(Course.SplitStations.Num()+1);
    for (double& T : Record.Times) Reader << T;
    Reader << Checksum;
    if (Reader.IsError() || Checksum!=FCrc::MemCrc32(Bytes.GetData(),Size-sizeof(uint32))
        || !Record.Valid(Course)) return false;
    Times=MoveTemp(Record.Times);
    return true;
}

bool FHillRecord::Save(const ACarHillCourse& Course, const FString& Path) const
{
    if (!Valid(Course)) return false;
    uint32 Version=1, Route=RouteKey(Course);
    FBufferArchive Bytes;
    Bytes << Version << Route;
    for (double T : Times) Bytes << T;
    uint32 Checksum=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());
    Bytes << Checksum;
    auto& Files=IFileManager::Get();
    const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString();
    Files.MakeDirectory(*FPaths::GetPath(Path),true);
    if (FFileHelper::SaveArrayToFile(Bytes,*Temp) && Files.Move(*Path,*Temp,true)) return true;
    Files.Delete(*Temp);
    return false;
}
