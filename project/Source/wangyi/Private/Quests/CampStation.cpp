#include "Quests/CampStation.h"

FString ACampStation::DisplayName() const
{
    switch (StationType)
    {
    case ECampStationType::Craft: return TEXT("合成台");
    case ECampStationType::Shop: return TEXT("商店");
    case ECampStationType::Storage: return TEXT("仓库");
    case ECampStationType::Departure: return TEXT("遗迹入口");
    default: return TEXT("委托板");
    }
}

