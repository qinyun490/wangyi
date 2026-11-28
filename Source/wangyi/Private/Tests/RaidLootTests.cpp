#if WITH_DEV_AUTOMATION_TESTS
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidLootTest,"Wangyi.Inventory.RaidLoot",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRaidLootTest::RunTest(const FString&)
{
    auto* Ground=NewObject<UInventoryComponent>();
    auto* Pack=NewObject<UInventoryComponent>();Pack->GridWidth=Pack->GridHeight=1;
    const FName Shard=TEXT("RuinsShard");
    int32 UID=Ground->AddItemAuto(Shard,4);
    int32 Owned=Pack->AddItemAuto(Shard,8);
    TestTrue(TEXT("Drop transfers only available room"),Pack->MoveDraggedItem(Ground,UID,false,{0,0},INDEX_NONE));
    FInventoryItem I;
    TestTrue(TEXT("Remainder stays on ground"),Ground->FindItem(UID,I) && I.StackCount==2);
    TestTrue(TEXT("Existing UID topped up"),Pack->FindItem(Owned,I) && I.StackCount==10);
    TestEqual(TEXT("Full bag collects zero"),Pack->ReceiveLoot(Shard,2),0);
    TestFalse(TEXT("Full stack rejects drag"),Pack->MoveDraggedItem(Ground,UID,false,{0,0},INDEX_NONE));

    FRaidLootPool Pool;Pool.Width=3;Pool.Height=1;
    Pool.ContinueChances={0.f,.8f};Pool.TierWeights.Add(ELootTier::Fine,1);
    FLootChoice Entry;Entry.Item=TEXT("StoneVest");Entry.Tier=ELootTier::Fine;
    Pool.Choices.Add(Entry);Entry.Item=TEXT("SurveyBlade");Pool.Choices.Add(Entry);
    auto* Box=NewObject<UInventoryComponent>();
    for(int Seed=0;Seed<20;++Seed){
        Box->LoadContents({});FRandomStream Random(Seed);Pool.Roll(Box,Random);
        auto Items=Box->GetGridItems();
        TestTrue(TEXT("Only a rotated sword fits narrow box"),Items.Num()==1 && Items[0].ItemID==Entry.Item && Items[0].bRotated);
    }
    Pool.Width=8;Pool.Height=9;Pool.Choices={Entry};Pool.ContinueChances={1.f,0.f,1.f};
    FRandomStream Random(35);Box->LoadContents({});Pool.Roll(Box,Random);
    TestEqual(TEXT("Stop at first failed continuation"),Box->GetGridItems().Num(),2);
    Pool.EmptyChance=1;Box->LoadContents({});Pool.Roll(Box,Random);
    TestTrue(TEXT("Empty roll stays empty"),Box->GetGridItems().IsEmpty());
    return true;
}
#endif
