#include "Gameplay/RaidDesign.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "UObject/StrongObjectPtr.h"

const URaidDesign* URaidDesign::Get()
{
 static TStrongObjectPtr<URaidDesign> Data(LoadObject<URaidDesign>(nullptr,TEXT("/Game/游戏数据/DA_全局规则.DA_全局规则")));
 return Data.Get();
}

// 每项记录仅保留一个当前值，RPC 不传 TMap。
int32 URaidDesign::Level(const TArray<FName>& Marks,FName Key)
{
 const FString Prefix=Key.ToString()+TEXT("=");
 for(FName Mark:Marks)
 {
  FString Entry=Mark.ToString();
  if(Entry.StartsWith(Prefix))return FCString::Atoi(*Entry+Prefix.Len());
 }
 return 0;
}
void URaidDesign::Award(TArray<FName>& Marks,FName Key,int32 Delta)
{
 const int32 Value=FMath::Clamp<int64>(int64(Level(Marks,Key))+Delta,0,MAX_int32);
 const FString Prefix=Key.ToString()+TEXT("=");
 Marks.RemoveAll([&](FName Mark){return Mark.ToString().StartsWith(Prefix);});
 Marks.Add(FName(*(Prefix+FString::FromInt(Value))));
}
FString FCampGate::Check(const URuinsQuestSave* S)const
{
 auto Meets=[&](const FCampRequirement& R){
  int32 Have=0;
  switch(R.Kind){
   case ECampRequirement::Craft: Have=S->CraftLevel;break;
   case ECampRequirement::Shop: Have=S->ShopLevel;break;
   case ECampRequirement::Storage: Have=S->StorageLevel;break;
   case ECampRequirement::Quest:return S->Completed.Contains(R.Key);
   case ECampRequirement::Blueprint:return URaidDesign::Level(S->Milestones,R.Key)>0;
   case ECampRequirement::Stat: Have=URaidDesign::Level(S->Milestones,R.Key);break;
   case ECampRequirement::Escape: Have=URaidDesign::Level(S->Milestones,"Escape");break;
   case ECampRequirement::Reputation: Have=URaidDesign::Level(S->Milestones,"Reputation");break;
   case ECampRequirement::Kill: Have=URaidDesign::Level(S->Milestones,FName(*(TEXT("Kill.")+R.Key.ToString())));break;
   case ECampRequirement::Submitted: Have=URaidDesign::Level(S->Milestones,FName(*(TEXT("Give.")+R.Key.ToString())));break;
   default:return false;
  }
  return Have>=FMath::Max(1,R.Count);
 };
 auto Hint=[](const FCampRequirement& R){return R.Hint.IsEmpty()?FString::Printf(TEXT("%s %s ≥ %d"),*StaticEnum<ECampRequirement>()->GetDisplayNameTextByValue(int64(R.Kind)).ToString(),*R.Key.ToString(),R.Count):R.Hint;};
 for(auto& R:All)if(!Meets(R))return TEXT("未解锁 · ")+Hint(R);
 if(Any.Num() && !Any.ContainsByPredicate(Meets)){
  TArray<FString> Hints;for(auto& R:Any)Hints.Add(Hint(R));return FString::Join(Hints,TEXT(" 或 "));
 }
 return {};
}

namespace {
template<class T> void ReadRows(UDataTable* Table,TArray<T>& Out)
{
 if(!Table || Table->GetRowStruct()!=T::StaticStruct())return;
 Out.Reset();
 auto Names=Table->GetRowNames(); Names.Sort(FNameLexicalLess());
 for(FName Name:Names)Out.Add(*Table->FindRow<T>(Name,TEXT("遗迹配置")));
}
TArray<FRaidTraining> Lessons;
}
const UCampCommerceSettings* URaidDesign::Catalog()
{
 auto* D=Get();
 auto* Base=GetDefault<UCampCommerceSettings>();
 if(!D)return Base;
 static TStrongObjectPtr<UCampCommerceSettings> Cache(DuplicateObject(Base,GetTransientPackage()));
 static uint64 Frame=MAX_uint64;
 if(Frame!=GFrameCounter){
#if !WITH_EDITOR
  if(Frame!=MAX_uint64)return Cache.Get();
#endif
  Frame=GFrameCounter;
  ReadRows(D->Recipes,Cache->Recipes);
  ReadRows(D->Prices,Cache->Prices);
  ReadRows(D->Training,Lessons);
  for(const auto& L:Lessons){
   FCampRecipe R;R.Materials=L.Materials;R.Gate=L.Gate;R.Fee=L.Fee;
   Cache->Recipes.Add(R);
  }
 }
 return Cache.Get();
}
const FRaidTraining* URaidDesign::Lesson(int32 Index)
{
 auto* C=Catalog();
 const int32 Start=C->Recipes.Num()-Lessons.Num();
 return Start>=0 && Index>=Start && Index<C->Recipes.Num()?&Lessons[Index-Start]:nullptr;
}
float URaidDesign::Bonus(const TArray<FName>& Marks,FName Key)
{
 Catalog();
 const int32 Rank=Level(Marks,Key);
 for(auto& R:Lessons)if(R.Stat==Key && Rank>0 && Rank==R.Rank)return R.Value;
 return 0;
}
const FRaidUpgrade* URaidDesign::Upgrade(ECampFacility Facility,int32 Level)
{
 auto* D=Get();
 FString Key=Facility==ECampFacility::Shop?TEXT("商店"):Facility==ECampFacility::Craft?TEXT("合成台"):TEXT("仓库");
 return D && D->Upgrades?D->Upgrades->FindRow<FRaidUpgrade>(FName(*(Key+FString::FromInt(Level+1))),TEXT("升级"),false):nullptr;
}
void URaidDesign::Capacity(const TArray<FName>& Marks,UInventoryComponent* Bag,UInventoryComponent* SafeBox)
{
 if(auto* D=Get()){
  if(Bag){
   const int32 Rows=int32(Bonus(Marks,"Pack"));
   Bag->GridWidth=FMath::Clamp(D->Pack.X+Rows/2,3,6);
   Bag->GridHeight=FMath::Clamp(D->Pack.Y+Rows,3,8);
  }
  if(SafeBox){
   const int32 Rank=int32(Bonus(Marks,"Safe"));
   SafeBox->GridWidth=FMath::Clamp(D->Safe.X+(Rank+1)/2,1,3);
   SafeBox->GridHeight=FMath::Clamp(D->Safe.Y+Rank/2,1,4);
  }
 }
}

TArray<FString> URaidDesignLibrary::AuditRaidDesign()
{
 TArray<FString> Errors;
#if WITH_EDITOR
 auto* D=URaidDesign::Get();
 auto* Items=GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
 if(!D || !Items || !D->Prices || !D->Recipes || !D->Training || !D->Monsters || !D->Grades || !D->Upgrades)
    return {TEXT("缺少全局配置或关联表")};
 auto Check=[&](bool Pass,FString Message){if(!Pass)Errors.Add(Message);};
 auto Known=[&](FName Key){return Items->GetRowMap().Contains(Key);};
 auto* Catalog=URaidDesign::Catalog();
 TSet<FName> Sources;
 for(auto& P:Catalog->Prices){
  Check(Known(P.Item),TEXT("商品缺失 ")+P.Item.ToString());
  if(!P.bSellOnly)Sources.Add(P.Item);
 }
 for(auto& Pair:D->Caches){
    if(!Pair.Value){Errors.Add(Pair.Key.ToString());continue;}
    auto& Pool=Pair.Value->Pool;
    for(auto& Choice:Pool.Choices){
        Check(Known(Choice.Item),TEXT("物品池缺失 ")+Choice.Item.ToString());
        if(Pool.TierWeights.FindRef(Choice.Tier)>0 && Choice.Weight>0)Sources.Add(Choice.Item);
    }
    for(auto& W:Pool.TierWeights)if(W.Value>0)
        Check(Pool.Choices.ContainsByPredicate([&](auto& C){return C.Tier==W.Key && C.Weight>0;}),TEXT("空品质池 ")+Pair.Key.ToString());
 }
 D->Monsters->ForeachRow<FMonsterLootProfile>(TEXT("校验"),[&](FName Key,const FMonsterLootProfile& M){
    Check(M.Monster.LoadSynchronous()!=nullptr,TEXT("怪物不存在 ")+Key.ToString());
    for(auto& R:M.Materials){
        Check(Known(R.Item) && R.MinCount>=1 && R.MaxCount>=R.MinCount && R.Chance>=0 && R.Chance<=1,Key.ToString()+TEXT(" 掉落配置无效"));
        if(R.Chance>0)Sources.Add(R.Item);
    }
 });
 for(auto& R:Catalog->Recipes)if(!R.Product.IsNone() && R.Product!="ServiceGear"){
    Check(Known(R.Product),TEXT("配方产物无效 ")+R.Product.ToString());Sources.Add(R.Product);
 }
 for(auto& R:Catalog->Recipes)for(auto& Cost:R.Materials)
    Check(Sources.Contains(Cost.Item),TEXT("无获取途径 ")+Cost.Item.ToString());
 Items->ForeachRow<FItemDefinition>(TEXT("物品"),[&](FName Key,const FItemDefinition& V){
    Check(Key==V.ItemID && V.SizeX>0 && V.SizeY>0 && V.MaxStackSize>0,Key.ToString());
    if(!V.Gear.IsNull())Check(V.Gear.LoadSynchronous()!=nullptr && V.MaxStackSize==1,TEXT("装备引用或堆叠错误 ")+Key.ToString());
 });
 // 在临时营地中跑预览、提交、重复请求和容量迁移，不接触真实账号。
 auto* GI=NewObject<UGameInstance>();
 auto* Camp=NewObject<URuinsQuests>(GI);
 Camp->bServerCampTransaction=true;
 Camp->State=NewObject<URuinsQuestSave>(Camp);
 Camp->InitStorage();
 Check(Camp->CampPack->GridWidth==D->Pack.X && Camp->Safe->GridWidth==D->Safe.X,TEXT("新档容量无效"));
 Camp->State->Credits=10000;
 for(int32 Index=0;Index<Catalog->Recipes.Num();++Index){
    auto* L=URaidDesign::Lesson(Index);
    if(!L || L->Stat!="Pack" || L->Rank!=1)continue;
    Camp->Warehouse->LoadContents({});
    FCampOrder Order;Order.Index=Index;
    Check(!Camp->QuoteCamp(Order).Issue.IsEmpty(),TEXT("材料不足未拒绝"));
    for(auto& M:L->Materials)Camp->Warehouse->ReceiveLoot(M.Item,M.Count);
    auto Preview=Camp->QuoteCamp(Order);
    Check(Preview.Issue.IsEmpty() && Camp->ConfirmCamp(Order,Preview),TEXT("训练提交失败 ")+Preview.Issue);
    Check(Camp->State->Credits==10000-L->Fee && Camp->Warehouse->Contents().IsEmpty(),TEXT("训练扣费异常"));
    Check(!Camp->ConfirmCamp(Order,Preview),TEXT("重复训练未拒绝"));
    Check(Camp->CampPack->GridHeight>D->Pack.Y,TEXT("背包未扩容"));
 }
 auto* Gun=Items->FindRow<FItemDefinition>("RoyalRay",TEXT("维护检查"),false);
 if(Gun && Gun->Gear.LoadSynchronous()){
    const auto* G=Gun->Gear.Get();
    FInventoryItem Used;Used.ItemID="RoyalRay";Used.UID=7;Used.InstanceId=FGuid::NewGuid();Used.Durability=1;Used.Energy=0;
    Camp->Warehouse->LoadContents({Used});
    Camp->Warehouse->ReceiveLoot(G->Fuel,1);
    FCampOrder Order;Order.Index=Catalog->Recipes.IndexOfByPredicate([](auto& R){return R.Product=="ServiceGear";});
    const int32 Balance=Camp->State->Credits;
    const auto Preview=Camp->QuoteCamp(Order);
    Check(Camp->ConfirmCamp(Order,Preview),TEXT("装备维护失败 ")+Preview.Issue);
    FInventoryItem Restored;
    Check(Camp->Warehouse->FindItem(7,Restored) && Restored.InstanceId==Used.InstanceId &&
          Restored.Energy==G->MaxEnergy && Restored.Durability==G->Life && Camp->State->Credits==Balance-G->Fee,TEXT("装备维护数值或实例异常"));
    Check(!Camp->ConfirmCamp(Order,Preview),TEXT("重复维护未拒绝"));
    FCampOrder Buy;Buy.Action=ECampAction::Buy;
    Buy.Index=Catalog->Prices.IndexOfByPredicate([](auto& P){return P.Item=="RareCache_Key";});
    Check(!Camp->QuoteCamp(Buy).Issue.IsEmpty(),TEXT("未达到信誉便可购买"));
    URaidDesign::Award(Camp->State->Milestones,"Reputation",100);
    Check(Camp->QuoteCamp(Buy).Issue.IsEmpty(),TEXT("信誉解锁未生效"));
 }
 Camp->State->GridVersion=1;Camp->State->SafeItems.Reset();
 FInventoryItem Big;Big.ItemID="B01SolarCore";Big.StackCount=1;Big.UID=10;
 Camp->State->SafeItems.Add(Big);Camp->InitStorage();
 Check(Camp->State->SafeItems.IsEmpty() && Camp->State->WarehouseItems.ContainsByPredicate([](auto& I){return I.ItemID=="B01SolarCore";}),TEXT("旧档溢出迁移失败"));
#endif
 return Errors;
}
