#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/RuinsRitual.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Quests/CampStation.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInteractionCollisionTest,
    "Wangyi.Interaction.ViewRayCollision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInteractionCollisionTest::RunTest(const FString&)
{
    UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"), World)) return false;

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Base(200000.f, 200000.f, 200000.f);

    struct FCase
    {
        AActor* Actor = nullptr;
        float Height = 0.f;
        FString Label;
    };
    TArray<FCase> Cases;

    auto Spawn = [&](UClass* Class, int32 Index, float Height, const TCHAR* Label)
    {
        FCase& Case = Cases.AddDefaulted_GetRef();
        Case.Actor = World->SpawnActor<AActor>(Class, Base + FVector(0.f, Index * 1000.f, 0.f),
            FRotator::ZeroRotator, Params);
        Case.Height = Height;
        Case.Label = Label;
    };

    // 交互查询体是本次新增的碰撞入口；用射线直接验证每类对象都能被视线命中。
    Spawn(ACampStation::StaticClass(), 0, 110.f, TEXT("营地设施"));
    Spawn(AExtractionChest::StaticClass(), 1, 50.f, TEXT("宝箱"));
    Spawn(ARaidGroundLoot::StaticClass(), 2, 20.f, TEXT("地面物品"));
    Spawn(AExtractionGold::StaticClass(), 3, 30.f, TEXT("金币"));
    Spawn(ARuinsCoreAltar::StaticClass(), 4, 60.f, TEXT("祭坛"));

    for (const FCase& Case : Cases)
    {
        if (!Case.Actor)
        {
            TestFalse(FString::Printf(TEXT("%s 生成失败"), *Case.Label), true);
            continue;
        }
        const FVector Location = Case.Actor->GetActorLocation();
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractionCollisionTest), false);
        World->LineTraceSingleByChannel(Hit, Location + FVector(-300.f, 0.f, Case.Height),
            Location + FVector(300.f, 0.f, Case.Height), ECC_Visibility, Query);
        TestTrue(FString::Printf(TEXT("%s 可被视线命中"), *Case.Label), Hit.GetActor() == Case.Actor);
    }

    // 门的碰撞体由 BeginPlay 中的 InitializeLeaves 创建；测试里手动建两扇门并初始化。
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube)
    {
        auto* Door = World->SpawnActor<ARuinsMapDoor>(ARuinsMapDoor::StaticClass(),
            Base + FVector(0.f, 6000.f, 0.f), FRotator::ZeroRotator, Params);
        auto* Left = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
            Base + FVector(0.f, 5950.f, 0.f), FRotator::ZeroRotator, Params);
        auto* Right = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
            Base + FVector(0.f, 6050.f, 0.f), FRotator::ZeroRotator, Params);
        if (Door && Left && Right)
        {
            Left->GetStaticMeshComponent()->SetStaticMesh(Cube);
            Right->GetStaticMeshComponent()->SetStaticMesh(Cube);
            Door->LeftLeaf = Left;
            Door->RightLeaf = Right;
            Door->InitializeLeaves();
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractionCollisionTest), false);
            const FVector Center = Door->GetActorLocation() + FVector(0.f, 0.f, 0.f);
            World->LineTraceSingleByChannel(Hit, Center + FVector(300.f, 0.f, 0.f),
                Center + FVector(-300.f, 0.f, 0.f), ECC_Visibility, Query);
            TestTrue(TEXT("机关门可被视线命中"), Hit.GetActor() == Door);
        }
        else
        {
            TestFalse(TEXT("机关门测试夹具生成失败"), true);
        }
        if (Door) World->DestroyActor(Door);
        if (Left) World->DestroyActor(Left);
        if (Right) World->DestroyActor(Right);
    }
    else
    {
        TestFalse(TEXT("加载基础方块网格失败"), true);
    }

    for (const FCase& Case : Cases)
        if (Case.Actor) World->DestroyActor(Case.Actor);
    return true;
}
#endif
