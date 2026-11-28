#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "Engine/DamageEvents.h"
#include "Game/SurvivalGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryComponent.h"

namespace
{
class FExerciseItemEffects : public IAutomationLatentCommand
{
public:
    explicit FExerciseItemEffects(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        UWorld* World = GEditor->PlayWorld;
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!PC)
        {
            if (GetCurrentRunTime() < 35.) return false;
            Test->AddError(TEXT("试玩世界未生成玩家控制器"));
            return true;
        }
        if (!Player.IsValid())
        {
            auto* Pawn = World->SpawnActor<ARuinsMapCharacter>(FVector(0,0,500), FRotator::ZeroRotator);
            if (!Test->TestNotNull(TEXT("探索者"),Pawn)) return true;
            Player = Pawn;
            PC->Possess(Pawn);
            Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            auto* Bag = Pawn->InventoryComponent;
            Bag->LoadContents({});
            Bag->ItemTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/物品/DT_物品总表"));
            if (!Test->TestNotNull(TEXT("正式物品表"),Bag->ItemTable)) return true;
            const int32 Armor = Bag->AddItemAuto("WardenPlate");
            const int32 Helm = Bag->AddItemAuto("StoneHelm");
            Test->TestTrue(TEXT("穿上胸甲"),Bag->Transfer(Bag, Armor, false, {}, 2));
            Test->TestTrue(TEXT("戴上头盔"),Bag->Transfer(Bag, Helm, false, {}, 3));
            Test->TestEqual(TEXT("护甲与头盔叠乘"),Pawn->GetVitals()->GetDamageScale(),.75f*.96f);
            Test->TestEqual(TEXT("重甲恢复速度"),Pawn->GetVitals()->GetStaminaRegen(),6.f);
            // Exercise real incoming damage without starting or saving a raid loadout.
            if (auto* Mode = World->GetAuthGameMode<ASurvivalGameMode>())
            {
                TGuardValue<EExtractionResult> Playing(Mode->Result, EExtractionResult::Playing);
                const float Hit = Pawn->TakeDamage(25.f, FDamageEvent(), nullptr, nullptr);
                Test->TestEqual(TEXT("25点伤害经双槽减伤为18"), Hit, 18.f);
                Test->TestEqual(TEXT("实际扣除18点生命"), Pawn->Health, 82.f);
                URuinsResourceEffect::Apply(*Pawn->GetAbilitySystemComponent(), 18.f, 0.f);
            }
            const auto Equipped = Bag->Contents();
            Bag->LoadContents(Equipped);
            Test->TestEqual(TEXT("读取装备存档没有重复加成"),Pawn->GetVitals()->GetDamageScale(),.75f*.96f);
            Test->TestTrue(TEXT("卸下胸甲"),Bag->Transfer(Bag, Armor, false, {0,0}, INDEX_NONE));
            Test->TestEqual(TEXT("头盔仍生效"),Pawn->GetVitals()->GetDamageScale(),.96f);
            Test->TestEqual(TEXT("卸甲恢复速度"),Pawn->GetVitals()->GetStaminaRegen(),10.f);
            Bag->LoadContents({});
            Test->TestEqual(TEXT("卸下所有装备"),Pawn->GetVitals()->GetDamageScale(),1.f);
            Left = Bag->AddItemAuto("FieldWrap",2);
            Right = Bag->AddItemAuto("FieldWrap",2);
            Kit = Bag->AddItemAuto("FieldKit",1);
            const int32 Tonic = Bag->AddItemAuto("FocusTonic",2);
            Test->TestFalse(TEXT("满血禁用绷带"),Pawn->UseInventoryStack(Right));
            Test->TestFalse(TEXT("满体力禁用醒神剂"),Pawn->UseInventoryStack(Tonic));
            auto* ASC = Pawn->GetAbilitySystemComponent();
            URuinsResourceEffect::Apply(*ASC,-42.f,-48.f);
            Test->TestTrue(TEXT("醒神剂即时使用"),Pawn->UseInventoryStack(Tonic));
            Test->TestEqual(TEXT("即时体力"),Pawn->GetVitals()->GetStamina(),87.f);
            Test->TestEqual(TEXT("醒神剂不回血"),Pawn->Health,58.f);
            CheckCount(Tonic,1);
            Test->TestTrue(TEXT("开始绷带"),Pawn->UseInventoryStack(Right));
            Test->TestFalse(TEXT("禁止同时急救"),Pawn->UseInventoryStack(Kit));
            Test->TestEqual(TEXT("引导前不回血"),Pawn->Health,58.f);
            CheckCount(Right,2);
            Pawn->GetCharacterMovement()->Velocity = FVector(100,0,0);
            Pawn->Tick(0.f);
            Pawn->GetCharacterMovement()->StopMovementImmediately();
            CheckCount(Right,2);
            Test->TestTrue(TEXT("移动打断后可重新用药"),Pawn->UseInventoryStack(Right));
            Deadline = World->GetTimeSeconds() + 2.2;
            return false;
        }
        if (World->GetTimeSeconds() < Deadline) return false;
        if (!bUsedKit)
        {
            Test->TestEqual(TEXT("绷带恢复20"),Player->Health,78.f);
            CheckCount(Left,2);
            CheckCount(Right,1);
            Test->TestTrue(TEXT("急救包开始"),Player->UseInventoryStack(Kit));
            Deadline = World->GetTimeSeconds() + 4.2;
            bUsedKit = true;
            return false;
        }
        Test->TestEqual(TEXT("急救封顶"),Player->Health,Player->MaxHealth);
        CheckCount(Kit,0);
        Test->TestFalse(TEXT("满血重复使用无效"),Player->UseInventoryStack(Right));
        CheckCount(Right,1);
        return true;
    }
private:
    void CheckCount(int32 UID,int32 Expected)
    {
        FInventoryItem Item;
        Test->TestEqual(TEXT("指定物品堆数量"),Player->InventoryComponent->FindItem(UID,Item)?Item.StackCount:0,Expected);
    }
    FAutomationTestBase* Test;
    TWeakObjectPtr<ARuinsMapCharacter> Player;
    int32 Left=0, Right=0, Kit=0;
    double Deadline=0;
    bool bUsedKit=false;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsItemEffectsTest,"Wangyi.Items.GAS",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRuinsItemEffectsTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Engine/Maps/Entry")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FExerciseItemEffects(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
