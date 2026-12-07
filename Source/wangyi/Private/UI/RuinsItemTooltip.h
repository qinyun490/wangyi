#pragma once

#include "CoreMinimal.h"

class SToolTip;
struct FItemDefinition;

TSharedRef<SToolTip> ItemToolTip(const FString& Name, const FItemDefinition* Definition,
    int32 Count, FIntPoint Size);
