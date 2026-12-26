// 系统：测试 / 职责：只读探测玩家与怪物动画资产（时长/根运动/足部行程）及怪物单节点行走配速 / 信号：无 / 方法：RunTest / 依赖：UAnimSequence, AMJEnemy_Basic, UWorld
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Characters/MJEnemy_Basic.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"

// Read-only diagnostic: dumps the real playback properties of the animation assets
// involved in the explorer sprint and enemy walk reports. Run with:
//   Automation RunTests Wangyi.Debug.AnimProbe
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAnimProbeTest, "Wangyi.Debug.AnimProbe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAnimProbeTest::RunTest(const FString& Parameters)
{
    const TCHAR* Explorer = TEXT("/Game/角色/探索者/");
    const TCHAR* ExplorerClips[] = {
        TEXT("A_探索者_待机"), TEXT("A_探索者_行走"), TEXT("A_探索者_奔跑"),
        TEXT("A_探索者_起跳"), TEXT("A_探索者_下落"), TEXT("A_探索者_落地") };
    const TCHAR* Monsters[] = { TEXT("M01"), TEXT("M02"), TEXT("B01"), TEXT("B02"), TEXT("H01") };

    TArray<FString> Paths;
    for (const TCHAR* Clip : ExplorerClips)
    {
        Paths.Add(FString::Printf(TEXT("%s%s.%s"), Explorer, Clip, Clip));
    }
    for (const TCHAR* Monster : Monsters)
    {
        Paths.Add(FString::Printf(TEXT("/Game/Monsters/Ruins/%s/Animations/A_%s_Walk.A_%s_Walk"), Monster, Monster, Monster));
    }

    for (const FString& Path : Paths)
    {
        UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
        if (!TestNotNull(*FString::Printf(TEXT("Load %s"), *Path), Clip)) continue;
        const USkeleton* Skeleton = Clip->GetSkeleton();
        UE_LOG(LogTemp, Display,
            TEXT("[AnimProbe] %s | len=%.4fs rateScale=%.3f rootMotion=%d forceRootLock=%d rootLock=%d keys=%d fps=%.2f skeleton=%s sync=%d"),
            *Clip->GetName(), Clip->GetPlayLength(), Clip->RateScale, Clip->bEnableRootMotion ? 1 : 0,
            Clip->bForceRootLock ? 1 : 0, int32(Clip->RootMotionRootLock), Clip->GetNumberOfSampledKeys(),
            Clip->GetSamplingFrameRate().AsDecimal(), Skeleton ? *Skeleton->GetName() : TEXT("<null>"),
            Clip->AuthoredSyncMarkers.Num());
        if (Skeleton)
        {
            const TArray<FMeshBoneInfo>& Bones = Skeleton->GetReferenceSkeleton().GetRefBoneInfo();
            TArray<FString> Names;
            for (const FMeshBoneInfo& Bone : Bones) Names.Add(Bone.Name.ToString());
            UE_LOG(LogTemp, Display, TEXT("[AnimProbe] %s bones(%d)=%s"), *Clip->GetName(), Names.Num(), *FString::Join(Names, TEXT(",")));
        }
        if (Skeleton && (Clip->GetName().Contains(TEXT("奔跑")) || Clip->GetName().Contains(TEXT("行走")) || Clip->GetName().Contains(TEXT("_Walk"))))
        {
            const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
            for (const TCHAR* FootBone : { TEXT("foot_l"), TEXT("foot_r") })
            {
                const int32 FootIndex = Ref.FindBoneIndex(FName(FootBone));
                if (FootIndex == INDEX_NONE) continue;
                FVector Min(1e9f), Max(-1e9f);
                double FootAbs = 0.0;
                for (int32 Phase = 0; Phase <= 8; ++Phase)
                {
                    const double Time = Clip->GetPlayLength() * Phase / 8.0;
                    FAnimExtractContext Context(Time);
                    FTransform Comp = FTransform::Identity;
                    for (int32 Bone = FootIndex; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
                    {
                        FTransform Local;
                        Clip->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Bone), Context, false);
                        Comp = Local * Comp;
                    }
                    const FVector P = Comp.GetLocation();
                    if (Phase == 0) { FootAbs = P.Size(); }
                    Min = FVector::Min(Min, P);
                    Max = FVector::Max(Max, P);
                }
                UE_LOG(LogTemp, Display, TEXT("[AnimProbe] %s %s comp-space abs0=%.2f range X(%.2f) Y(%.2f) Z(%.2f)"),
                    *Clip->GetName(), FootBone, FootAbs, Max.X - Min.X, Max.Y - Min.Y, Max.Z - Min.Z);
            }
            const TCHAR* BoneNames[] = { TEXT("pelvis"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("foot_l"), TEXT("foot_r") };
            const float Len = Clip->GetPlayLength();
            for (const TCHAR* BoneName : BoneNames)
            {
                const int32 BoneIndex = Ref.FindBoneIndex(FName(BoneName));
                if (BoneIndex == INDEX_NONE) continue;
                FString Samples;
                for (int32 Phase = 0; Phase <= 4; ++Phase)
                {
                    const double Time = Len * Phase / 4.0;
                    FTransform BoneTransform;
                    Clip->GetBoneTransform(BoneTransform, FSkeletonPoseBoneIndex(BoneIndex), FAnimExtractContext(Time), false);
                    const FVector Loc = BoneTransform.GetLocation();
                    const FRotator Rot = BoneTransform.GetRotation().Rotator();
                    Samples += FString::Printf(TEXT(" p%d[loc(%.1f,%.1f,%.1f) rotP(%.1f) rotY(%.1f)]"),
                        Phase, Loc.X, Loc.Y, Loc.Z, Rot.Pitch, Rot.Yaw);
                }
                UE_LOG(LogTemp, Display, TEXT("[AnimProbe] %s %s:%s"), *Clip->GetName(), BoneName, *Samples);
            }
        }
    }
    return true;
}

// Runtime diagnostic for the enemy walk report: does the single-node walk
// actually advance after BeginPlay, and does it keep advancing while the
// scheduler moves the actor kinematically?
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAnimRuntimeProbeTest, "Wangyi.Debug.AnimRuntimeProbe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAnimRuntimeProbeTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
    WorldContext.SetCurrentWorld(World);
    World->SetGameInstance(NewObject<UGameInstance>());
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("GameMode installed"), World->SetGameMode(FURL())))
    {
        World->DestroyWorld(false);
        return false;
    }
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AMJEnemy_Basic* Enemy = World->SpawnActor<AMJEnemy_Basic>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
    if (!TestNotNull(TEXT("Enemy"), Enemy)) { World->DestroyWorld(false); return false; }
    Enemy->DispatchBeginPlay();

    USkeletalMeshComponent* Mesh = Enemy->GetMesh();
    UAnimSingleNodeInstance* Single = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
    UE_LOG(LogTemp, Display,
        TEXT("[AnimProbe] Enemy begin: begun=%d mesh=%s asset=%s single=%s playing=%d looping=%d rate=%.3f pos=%.3f tickOption=%d pause=%d globalRate=%.2f tickEnabled=%d"),
        Enemy->HasActorBegunPlay() ? 1 : 0, Mesh ? *GetNameSafe(Mesh->GetSkeletalMeshAsset()) : TEXT("<null>"),
        Single && Single->GetCurrentAsset() ? *Single->GetCurrentAsset()->GetName() : TEXT("<null>"),
        Single ? TEXT("yes") : TEXT("no"), Single && Single->IsPlaying() ? 1 : 0, Single && Single->IsLooping() ? 1 : 0,
        Single ? Single->GetPlayRate() : 0.f, Mesh ? Mesh->GetPosition() : 0.f,
        Mesh ? int32(Mesh->VisibilityBasedAnimTickOption) : -1, Mesh && Mesh->bPauseAnims ? 1 : 0,
        Mesh ? Mesh->GlobalAnimRateScale : 0.f, Mesh && Mesh->IsComponentTickEnabled() ? 1 : 0);

    Enemy->SetSchedulerDriven(true);
    for (int32 Step = 0; Step < 6; ++Step)
    {
        Enemy->SetActorLocation(Enemy->GetActorLocation() + FVector(80.f, 0.f, 0.f));
        World->Tick(ELevelTick::LEVELTICK_All, 0.2f);
        GFrameCounter++;
        UE_LOG(LogTemp, Display, TEXT("[AnimProbe] Enemy step %d: asset=%s playing=%d rate=%.3f pos=%.3f loc=%s"),
            Step, Single && Single->GetCurrentAsset() ? *Single->GetCurrentAsset()->GetName() : TEXT("<null>"),
            Single && Single->IsPlaying() ? 1 : 0, Single ? Single->GetPlayRate() : 0.f,
            Mesh ? Mesh->GetPosition() : 0.f, *Enemy->GetActorLocation().ToCompactString());
    }
    // 80cm / 0.2s = 400cm/s；按 145cm/s 基准应约为 2.7 倍速，绝不还是固定 ~1.0。
    TestTrue(TEXT("Scheduled walk rate follows actual displacement"),
        Single && Single->GetPlayRate() > 1.5f);

    World->DestroyWorld(false);
    return true;
}
#endif
