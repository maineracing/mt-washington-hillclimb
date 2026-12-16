#pragma once
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include <filesystem>

namespace CarSettings
{
    inline std::filesystem::path ExternalPath(const FString& Path)
    {
        const FString Full=IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Path);
#if PLATFORM_WINDOWS
        return std::filesystem::path(*Full);
#else
        return std::filesystem::path(TCHAR_TO_UTF8(*Full));
#endif
    }

    inline bool Save(const FString& Path,const FString& Data)
    {
        auto& Files=IFileManager::Get();
        const FString Dir=FPaths::GetPath(Path);
        if (!Files.DirectoryExists(*Dir) && !Files.MakeDirectory(*Dir,true)) return false;
        const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".tmp");
        if (FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {
            // UE's generic Move(Replace=true) deletes the destination first.
            // Rename in the same directory so failure keeps the last good file.
            std::error_code Error;
            std::filesystem::rename(ExternalPath(Temp),ExternalPath(Path),Error);
            if (!Error) return true;
        }
        Files.Delete(*Temp);
        return false;
    }
}
