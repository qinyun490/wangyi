#pragma once
#include "CoreMinimal.h"
class UInventoryComponent;
class URuinsQuests;
class SWidget;
struct FStorageView
{
    TSharedRef<SWidget> Make(URuinsQuests* Profile,UInventoryComponent* Pack,FSimpleDelegate Close);
    TWeakPtr<SWidget> FocusTarget;
};
