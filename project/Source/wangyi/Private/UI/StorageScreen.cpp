#include "UI/StorageScreen.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/NativeWidgetHost.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSpacer.h"

TSharedRef<SWidget> UStorageRegion::RebuildWidget()
{
    if(!IsDesignTime())return SNew(SSpacer);
    auto Preview=SNew(SUniformGridPanel).SlotPadding(1);
    for(int Y=0;Y<FMath::Clamp(PreviewRows,1,32);++Y)
        for(int X=0;X<FMath::Clamp(PreviewColumns,1,32);++X)
            Preview->AddSlot(X,Y)[SNew(SBorder).BorderBackgroundColor(FLinearColor(.11,.19,.21,1))];
    return Preview;
}
void UStorageScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if(auto* B=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton"))))B->OnClicked.AddDynamic(this,&UStorageScreen::UpgradeClicked);
    if(CloseButton)CloseButton->OnClicked.AddDynamic(this,&UStorageScreen::CloseClicked);
    if(DepositButton)DepositButton->OnClicked.AddDynamic(this,&UStorageScreen::DepositClicked);
}
