// 系统：游戏 / 职责：遗迹毒雾区域实现（按服务端对局时间激活/预警、体积视觉、对所有有效参与者结算伤害） / 信号：OnFogChanged / 方法：Tick, OnRep_FogState, GetLifetimeReplicatedProps / 依赖：AExtractionFogZone, ASurvivalGameMode, ARuinsMapCharacter
#include "Gameplay/ExtractionActors.h"
#include "Components/BoxComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Game/RuinsMapGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
AExtractionFogZone::AExtractionFogZone()
{
 PrimaryActorTick.bCanEverTick=true;
 bReplicates=true;
 // 视觉体积盒：默认用引擎自带半透明无光照材质，颜色由 Color 参数的 A 通道控制透明度
 static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
 static ConstructorHelpers::FObjectFinder<UMaterialInterface> FogMat(TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
 FogVolume=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FogVolume"));
 FogVolume->SetupAttachment(Bounds);
 if (CubeMesh.Succeeded()) FogVolume->SetStaticMesh(CubeMesh.Object);
 if (FogMat.Succeeded()) FogVolume->SetMaterial(0, FogMat.Object);
 FogVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 FogVolume->SetGenerateOverlapEvents(false);
 FogVolume->SetCastShadow(false);
 FogVolume->SetCanEverAffectNavigation(false);
 FogVolume->bReceivesDecals=false;
 FogVolume->SetVisibility(false);
 FogVolume->SetRelativeLocation(FVector::ZeroVector);
}
void AExtractionFogZone::EnsureFogMID()
{
 if (!FogMID && FogVolume)
 {
  FogMID=FogVolume->CreateDynamicMaterialInstance(0);
 }
}
void AExtractionFogZone::BeginPlay()
{
 Super::BeginPlay();
 EnsureFogMID();
 UpdateFogVisual();
}
void AExtractionFogZone::OnConstruction(const FTransform& Transform)
{
 Super::OnConstruction(Transform);
 // 编辑器里也要能看见体积盒，方便摆放和检查覆盖范围
 EnsureFogMID();
 UpdateFogVisual();
}
void AExtractionFogZone::UpdateFogVisual()
{
 if (!FogVolume) return;
 // 区域范围存的是半尺寸；引擎 Cube 资产是 100x100x100，所以缩放 = 半尺寸/50
 const FVector Ext = Bounds ? Bounds->GetUnscaledBoxExtent() : FVector(200.f,200.f,150.f);
 FogVolume->SetRelativeScale3D(FVector(
  FMath::Max(1.f,Ext.X)/50.f, FMath::Max(1.f,Ext.Y)/50.f, FMath::Max(1.f,Ext.Z)/50.f));

 // 编辑器中始终显示（淡蓝预览）；运行时仅预警/激活时显示
 const bool bGame = GetWorld() && GetWorld()->IsGameWorld();
 FogVolume->SetVisibility(bGame ? (bActive || bWarning) : true);
 if (FogMID)
 {
  FLinearColor C;
  if (!bGame)      C = EditorPreviewColor;
  else if (bActive) C = ActiveColor;
  else              C = WarningColor;
  FogMID->SetVectorParameterValue(TEXT("Color"), C);
 }
}
void AExtractionFogZone::OnRep_FogState()
{
 EnsureFogMID();
 OnFogChanged();
 UpdateFogVisual();
}
void AExtractionFogZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);
 DOREPLIFETIME(AExtractionFogZone, bActive);
 DOREPLIFETIME(AExtractionFogZone, bWarning);
 DOREPLIFETIME(AExtractionFogZone, FogElapsed);
}
void AExtractionFogZone::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || !Mode || !Mode->IsRunning()) return;
 FogElapsed=Mode->Elapsed;
 const bool Active=Mode->Elapsed>=ActivateAt;
 const bool Warning=!Active && Mode->Elapsed>=ActivateAt-FMath::Max(0.f,WarningSeconds);
 if (Active!=bActive || Warning!=bWarning)
 {
  bActive=Active; bWarning=Warning;
  OnFogChanged();
  UpdateFogVisual();
  ForceNetUpdate();
 }
 // 每个有效参与者独立判断毒雾与安全区；死亡/已撤离/已结算角色由 IsActiveRaidPlayer 排除。
 for (TActorIterator<ARuinsMapCharacter> It(GetWorld()); It; ++It)
 {
  ARuinsMapCharacter* Player=*It;
  if (!Mode->IsActiveRaidPlayer(Player)) continue;
  bool bSafe=false;
  for (TActorIterator<AExtractionZone> Zone(GetWorld()); Zone; ++Zone)
   if (!Zone->IsA<AExtractionFogZone>() && Zone->ContainsPlayer(Player)) { bSafe=true; break; }
  if (bActive && !bSafe && ContainsPlayer(Player))
   UGameplayStatics::ApplyDamage(Player,FMath::Max(0.f,DamagePerSecond)*DeltaSeconds,nullptr,this,nullptr);
 }
 if (bActive && !bTreasureSpawned && TreasureClass && Mode->Elapsed>=TreasureAt)
 {
  if(auto* Treasure=GetWorld()->SpawnActor<AExtractionChest>(TreasureClass,GetActorTransform())){
      Treasure->RelicID="MistPearl";bTreasureSpawned=true;
  }
 }
}




