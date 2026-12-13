#include "Quests/RuinsQuests.h"
#include "Gameplay/RaidDesign.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "GameFramework/PlayerController.h"
#include "Quests/CampResident.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

bool FRuinsQuest::Unlocked(const TSet<FName>& Done) const
{
 for (const auto& Group : Requires)
 {
  int32 Matches=0;
  for (FName Key : Group.IDs) Matches+=Done.Contains(Key);
  if (Group.IDs.IsEmpty() || (Group.bAny ? Matches==0 : Matches!=Group.IDs.Num())) return false;
 }
 return true;
}
TArray<FString> URuinsQuestList::QuestIDs() const
{
 TArray<FString> Out;
 for (const auto& Q : Quests) Out.Add(Q.ID.ToString());
 return Out;
}
const FRuinsQuest* URuinsQuestList::Find(FName ID) const
{
 return Quests.FindByPredicate([ID](const FRuinsQuest& Q){return Q.ID==ID;});
}
FString URuinsQuestList::Issues() const
{
 TArray<FString> Errors;
 TSet<FName> Seen,Reach;
 for (const auto& Q : Quests)
 {
  if (Q.ID.IsNone() || Seen.Contains(Q.ID) || Q.Count<1 || Q.Reward<0 || Q.Title.IsEmpty() ||
      (Q.Goal==EQuestGoal::Kill && Q.Enemy.IsNull()) || (Q.Goal==EQuestGoal::Deliver && Q.Item.IsNone()) ||
      (Q.Goal==EQuestGoal::SurveyExtract && Q.Count!=1))
   Errors.Add(Q.ID.ToString()+TEXT("：编号重复、为空或目标设置不完整"));
  Seen.Add(Q.ID);
  for (const auto& G : Q.Requires)
  {
   if (G.IDs.IsEmpty()) Errors.Add(Q.ID.ToString()+TEXT("：空条件组"));
   for (FName ID : G.IDs) if (ID==Q.ID || !Find(ID)) Errors.Add(Q.ID.ToString()+TEXT("：无效前置 ")+ID.ToString());
  }
 }
 int32 Last;
 do {
  Last=Reach.Num();
  for (const auto& Q : Quests) if (Q.Unlocked(Reach)) Reach.Add(Q.ID);
 } while(Last!=Reach.Num());
 for (const auto& Q : Quests) if (!Reach.Contains(Q.ID)) Errors.Add(Q.ID.ToString()+TEXT("：从初始状态不可达"));
 return FString::Join(Errors,TEXT("\n"));
}
void URuinsQuestList::CheckRelationships()
{
 RelationshipReport=Issues();
 if (RelationshipReport.IsEmpty()) RelationshipReport=TEXT("关系检查通过");
 for (const auto& Q : Quests)
 {
  TArray<FString> Links;
  for (const auto& Child : Quests) for (const auto& Group : Child.Requires)
   if (Group.IDs.Contains(Q.ID)) Links.AddUnique(Child.Title.ToString());
  if (!Links.IsEmpty()) RelationshipReport+=TEXT("\n")+Q.Title.ToString()+TEXT(" → ")+FString::Join(Links,TEXT("、"));
 }
}
void URuinsQuestList::PostLoad(){Super::PostLoad();CheckRelationships();}
#if WITH_EDITOR
void URuinsQuestList::PostEditChangeProperty(FPropertyChangedEvent& Change){Super::PostEditChangeProperty(Change);CheckRelationships();}
#endif

void URuinsQuests::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 List=LoadObject<URuinsQuestList>(nullptr,TEXT("/Game/任务/DA_遗迹任务列表.DA_遗迹任务列表"));
 if (UGameplayStatics::DoesSaveGameExist(ProfileSlot,0))
 {
  State=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(ProfileSlot,0));
  if (!State) {bWritable=false;Error=TEXT("委托存档读取失败");}
 }
 if (!State) State=NewObject<URuinsQuestSave>(this);
 InitStorage();
 if (GEngine)
 {
  GEngine->OnNetworkFailure().AddUObject(this, &URuinsQuests::HandleNetworkFailure);
  GEngine->OnTravelFailure().AddUObject(this, &URuinsQuests::HandleTravelFailure);
 }
}

void URuinsQuests::Deinitialize()
{
 if (GEngine)
 {
  GEngine->OnNetworkFailure().RemoveAll(this);
  GEngine->OnTravelFailure().RemoveAll(this);
 }
 if (UWorld* World = GetWorld())
  World->GetTimerManager().ClearTimer(CampRecoveryTimer);
 Super::Deinitialize();
}

void URuinsQuests::SetRaidCampURL(const FString& URL)
{
 RaidCampURL = URL;
 RecoveryAttempts = 0;
 bRecoveryTraveling = false;
 NetworkRecoveryStatus.Reset();
}

void URuinsQuests::ClearRaidCampURL()
{
 RaidCampURL.Reset();
 RecoveryAttempts = 0;
 bRecoveryTraveling = false;
 NetworkRecoveryStatus.Reset();
 if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(CampRecoveryTimer);
}

void URuinsQuests::HandleNetworkFailure(UWorld*, UNetDriver*, ENetworkFailure::Type, const FString&)
{
 ScheduleCampRecovery(TEXT("网络连接失败"));
}

void URuinsQuests::HandleTravelFailure(UWorld*, ETravelFailure::Type, const FString&)
{
 ScheduleCampRecovery(TEXT("地图切换失败"));
}

void URuinsQuests::ScheduleCampRecovery(const FString& Reason)
{
 if (RaidCampURL.IsEmpty() || bRecoveryTraveling) return;
 UWorld* World = GetWorld();
 auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
 if (!World || !PC) return;
 if (RecoveryAttempts >= 3)
 {
  NetworkRecoveryStatus = TEXT("营地服务器不可达，请检查营地进程后重试");
  return;
 }
 ++RecoveryAttempts;
 bRecoveryTraveling = true;
 NetworkRecoveryStatus = FString::Printf(TEXT("%s，正在返回营地（%d/3）"), *Reason, RecoveryAttempts);
 World->GetTimerManager().SetTimer(CampRecoveryTimer, this, &URuinsQuests::AttemptCampRecovery, 1.f, false);
}

void URuinsQuests::AttemptCampRecovery()
{
 auto* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
 if (!PC || RaidCampURL.IsEmpty()) { bRecoveryTraveling = false; return; }
 bRecoveryTraveling = false;
 PC->ClientTravel(RaidCampURL, TRAVEL_Absolute);
}
bool URuinsQuests::Commit(URuinsQuestSave* Next)
{
 if (!bWritable || (!bServerCampTransaction && !UGameplayStatics::SaveGameToSlot(Next,ProfileSlot,0))) {Error=TEXT("存档失败，请检查存储空间后重试");return false;}
 State=Next;Error.Reset();return true;
}
const FRuinsQuest* URuinsQuests::Active() const {return List ? List->Find(State->Active) : nullptr;}
bool URuinsQuests::Hub() const {if (bServerCampTransaction) return true;
 const auto* World = GetWorld();
 const auto* PC = World ? World->GetFirstPlayerController() : nullptr;
 return World && (World->GetAuthGameMode<AQuestHubMode>() ||
    (World->GetNetMode() == NM_Client && PC && PC->GetPawn<ACampResident>()));}
bool URuinsQuests::Accept(FName ID)
{
 if (UsesRemoteCamp()) { RequestRemoteCamp(FString::Printf(TEXT("accept|%d|%s"), RemoteCampRevision, *ID.ToString())); return false; }
 const auto* Q=List ? List->Find(ID):nullptr;
 if (!Hub() || !State->Active.IsNone() || !Q || State->Completed.Contains(ID) || !Q->Unlocked(State->Completed)) return false;
 auto* N=DuplicateObject(State.Get(),this); N->Active=ID;N->Progress=0;return Commit(N);
}
bool URuinsQuests::Abandon()
{
 if (UsesRemoteCamp()) { RequestRemoteCamp(FString::Printf(TEXT("abandon|%d"), RemoteCampRevision)); return false; }
 if (!Hub() || State->Active.IsNone()) return false;
 auto* N=DuplicateObject(State.Get(),this);N->Active=NAME_None;N->Progress=0;return Commit(N);
}
int32 URuinsQuests::Score(const FRuinsQuest& Q) const
{
 if(Q.Goal!=EQuestGoal::Deliver) return State->Active==Q.ID ? State->Progress : 0;
 int32 Total=0;
 for(const auto& I:State->WarehouseItems) if(I.ItemID==Q.Item) Total+=I.StackCount;
 return Total;
}
bool URuinsQuests::Claim()
{
 if (UsesRemoteCamp()) { RequestRemoteCamp(FString::Printf(TEXT("deliver|%d"), RemoteCampRevision)); return false; }
 const auto* Q=Active();if (!Hub() || !Q || State->Completed.Contains(Q->ID) || Score(*Q)<Q->Count) return false;
 auto* N=DuplicateObject(State.Get(),this);
 if (Q->Goal==EQuestGoal::Deliver) {
  int32 Left=Q->Count;
  for(int32 i=N->WarehouseItems.Num()-1;i>=0 && Left>0;--i){
   auto& I=N->WarehouseItems[i];if(I.ItemID!=Q->Item)continue;
   int32 Used=FMath::Min(Left,I.StackCount);I.StackCount-=Used;Left-=Used;
   if(I.StackCount==0)N->WarehouseItems.RemoveAt(i);
  }
 }
 N->Credits+=Q->Reward;N->Completed.Add(Q->ID);N->Active=NAME_None;N->Progress=0;
 if(!Commit(N)) return false;
 Warehouse->LoadContents(State->WarehouseItems);return true;
}
void URuinsQuests::Kill(APawn* Pawn)
{
 if(bRun && Pawn && State){
  auto* S=DuplicateObject(State.Get(),this);URaidDesign::Award(S->Milestones,FName(*(TEXT("Kill.")+Pawn->GetClass()->GetName())));Commit(S);
 }
 const auto* Q=Active();
 if (!bRun || !Pawn || !Q || Q->Goal!=EQuestGoal::Kill || State->Progress>=Q->Count) return;
 const UClass* Target=Q->Enemy.LoadSynchronous();
 if (!Target || !Pawn->IsA(Target)) return;
 auto* N=DuplicateObject(State.Get(),this);++N->Progress;Commit(N);
}
bool URuinsQuests::SitePending() const
{
 const auto* Q=Active();
 return bRun && !bSurveyed && Q && Q->Goal==EQuestGoal::SurveyExtract && State->Progress==0;
}
bool URuinsQuests::NearSite(const FVector& P) const
{
 return SitePending() && FVector::Dist(P,Active()->Site)<350;
}
bool URuinsQuests::Survey(const FVector& P){if (!NearSite(P)) return false;bSurveyed=true;return true;}
bool URuinsQuests::Finish(bool Success,const UInventoryComponent* Inv)
{
 if (!bRun) return true;
 if (Success)
 {
  auto* N=DuplicateObject(State.Get(),this);
  URaidDesign::Award(N->Milestones,"Escape");
  if (Inv) N->PackItems=Inv->Contents();
  N->SafeItems=Safe->Contents();
  if (bSurveyed) N->Progress=1;
  if (!Commit(N)) return false;
 }
 CampPack->LoadContents(State->PackItems);RunBag.Reset();bRun=false;bSurveyed=false;return true;
}
FString URuinsQuests::Track(const UInventoryComponent* Inv) const
{
 const auto* Q=Active();if (!Q) return {};
 FString Text=Q->Title.ToString()+TEXT("  |  ");
 if (Score(*Q)>=Q->Count) return Text+TEXT("目标已达成 · 返回营地交付");
 if (Q->Goal==EQuestGoal::SurveyExtract) return Text+(bSurveyed ? TEXT("调查完成 · 安全撤离") : Q->Instruction.ToString());
 if (Q->Goal==EQuestGoal::Deliver)
 {
  int32 Held=0;
  if (Inv) {for (const auto& I : Inv->GetGridItems()) if (I.ItemID==Q->Item) Held+=I.StackCount;
   for (const auto& S : Inv->GetSlots()) if(S.Item.ItemID==Q->Item) Held+=S.Item.StackCount;}
  return Text+FString::Printf(TEXT("%s · 仓库 %d / %d · 随身 %d（撤离后入库）"),*Q->Instruction.ToString(),Score(*Q),Q->Count,Held);
 }
 return Text+FString::Printf(TEXT("%s  %d / %d"),*Q->Instruction.ToString(),Score(*Q),Q->Count);
}

bool URuinsQuests::SelectLocalCampProfile(const FString& Name)
{
    if (Name != TEXT("A") && Name != TEXT("B") && Name != TEXT("C")) return false;
    const FString Slot = TEXT("LocalCamp_") + Name;
    URuinsQuestSave* Next = nullptr;
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        Next = Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
        if (!Next) return false;
    }
    else Next = NewObject<URuinsQuestSave>(this);
    if (State && State->RaidAccountCredential != Next->RaidAccountCredential) ResetCampNetworkState();
    ProfileSlot = Slot;
    State = Next;
    bWritable = true;
    Error.Reset();
    InitStorage();
    return true;
}
