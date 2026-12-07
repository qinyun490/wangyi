#include "Game/RaidExtractionReceipt.h"

#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

const URaidExtractionReceipt* URaidExtractionReceipt::Load(const FGuid& Raid, int32 Seat)
{
    if (!Raid.IsValid() || Seat < 0 || Seat >= 3) return nullptr;
    const FString Path = FPaths::ProjectSavedDir() / TEXT("RaidReceipts") /
        FString::Printf(TEXT("%s_%d.sav"), *Raid.ToString(EGuidFormats::Digits), Seat);
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return nullptr;
    const auto* Receipt = Cast<URaidExtractionReceipt>(UGameplayStatics::LoadGameFromMemory(Bytes));
    return Receipt && Receipt->RaidId == Raid && Receipt->Seat == Seat ? Receipt : nullptr;
}

bool URaidExtractionReceipt::SaveOnce()
{
    if (!RaidId.IsValid() || Seat < 0 || Seat >= 3) return false;
    const FString Folder = FPaths::ProjectSavedDir() / TEXT("RaidReceipts");
    IFileManager& Files = IFileManager::Get();
    if (!Files.DirectoryExists(*Folder) && !Files.MakeDirectory(*Folder, true)) return false;

    const FString Path = Folder / FString::Printf(TEXT("%s_%d.sav"), *RaidId.ToString(EGuidFormats::Digits), Seat);
    if (Files.FileExists(*Path))
    {
        TArray<uint8> ExistingBytes;
        if (!FFileHelper::LoadFileToArray(ExistingBytes, *Path)) return false;
        const auto* Existing = Cast<URaidExtractionReceipt>(UGameplayStatics::LoadGameFromMemory(ExistingBytes));
        return Existing && Existing->RaidId == RaidId && Existing->Seat == Seat && Existing->AccountId == AccountId && Existing->Outcome == Outcome && Existing->ClaimTicket == ClaimTicket;
    }

    const FString Temp = Path + TEXT(".pending");
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(this, Bytes) ||
        !FFileHelper::SaveArrayToFile(Bytes, *Temp)) return false;

    // 临时文件和正式文件在同一目录，写完后再发布。
    return Files.Move(*Path, *Temp, false, false, false, true);
}
