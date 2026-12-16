// 系统：遗迹玩法数据 / 职责：遗迹全局规则与装备/容器数据资产，既是策划配置入口，也向玩法代码提供统一查询与成长/容量换算 / 信号：无 / 方法：Get, Catalog, Lesson, Bonus, Award, Level, Upgrade, Capacity, AuditRaidDesign / 依赖：UDataAsset, UBlueprintFunctionLibrary, FRaidLootPool, FCampGate, FCampRecipe, FItemDefinition, URuinsQuests
#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Gameplay/RaidLoot.h"
#include "Quests/CampCommerce.h"
#include "RaidDesign.generated.h"

class UInventoryComponent;

UENUM()
enum class ERaidStrike:uint8 {
 Default UMETA(DisplayName="按现有武器或技能推断"),
 Blade UMETA(DisplayName="剑挥砍"), Hammer UMETA(DisplayName="锤挥击"),
 Bow UMETA(DisplayName="弩射击"), Caster UMETA(DisplayName="辉光射击")
};
UENUM()
enum class EGearPower:uint8 { Beam UMETA(DisplayName="贯光"), Burst UMETA(DisplayName="震击"), Restore UMETA(DisplayName="复苏") };

UCLASS(BlueprintType,meta=(DisplayName="遗迹装备"))
class WANGYI_API URaidGear:public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,Category="普通攻击",meta=(DisplayName="动作类型")) ERaidStrike Strike=ERaidStrike::Default;
 UPROPERTY(EditAnywhere,Category="普通攻击",meta=(DisplayName="弹药物品",ToolTip="留空时弩消耗石尖弩矢，辉光射击消耗辉光弹。")) FName Ammo;
 UPROPERTY(EditAnywhere,Category="普通攻击",meta=(DisplayName="攻击间隔（0 沿用动作）",ClampMin="0")) float Interval=0;
 UPROPERTY(EditAnywhere,Category="普通攻击",meta=(DisplayName="握持偏移")) FTransform GripOffset;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="技能")) EGearPower Power=EGearPower::Beam;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="最大能量")) int32 MaxEnergy=120;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="每次耗能")) int32 Cost=30;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="耐久上限")) int32 Life=100;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="冷却秒数")) float Cooldown=15;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="普通攻击")) float BaseDamage=35;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="技能强度")) float Magnitude=65;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="作用距离（厘米）")) float Range=3000;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="对玩家倍率")) float PvP=.45f;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="对怪物倍率")) float PvE=1;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="对首领倍率")) float Boss=.85f;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="能量颜色")) FLinearColor Tint=FLinearColor::Yellow;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="充能材料")) FName Fuel;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="维护费用")) int32 Fee=60;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="手持模型")) TSoftObjectPtr<UStaticMesh> Model;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="施放音效")) TSoftObjectPtr<USoundBase> Sound;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="自定义技能类")) TSoftClassPtr<class UGameplayAbility> Ability;
};
UCLASS(BlueprintType,meta=(DisplayName="遗迹容器"))
class WANGYI_API URaidCache:public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="物品池与搜索")) FRaidLootPool Pool;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="可选箱体模型")) TSoftObjectPtr<UStaticMesh> Body;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="开盖时长（秒）",ClampMin="0.1")) float OpenTime=.55f;
};
USTRUCT()
struct FRaidTraining:public FTableRowBase
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="成长项目")) FName Stat;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="显示名称")) FString Label;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="目标等级")) int32 Rank=1;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="本级累计效果")) float Value=1;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="消耗委托币")) int32 Fee=100;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="提交材料")) TArray<FCampIngredient> Materials;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="前置条件")) FCampGate Gate;
};
USTRUCT()
struct FRaidUpgrade:public FTableRowBase
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,meta=(DisplayName="升级材料")) TMap<FName,int32> Costs;
 UPROPERTY(EditAnywhere,meta=(DisplayName="升级费用")) int32 Fee=100;
 UPROPERTY(EditAnywhere,meta=(DisplayName="提升数值")) int32 Bonus=1;
};
USTRUCT()
struct FRaidGrade:public FTableRowBase
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,meta=(DisplayName="品质名称")) FString Label;
 UPROPERTY(EditAnywhere,meta=(DisplayName="品质颜色")) FLinearColor Tint=FLinearColor::White;
};
UCLASS(BlueprintType,meta=(DisplayName="遗迹全局规则"))
class WANGYI_API URaidDesign:public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="合成配方")) TObjectPtr<UDataTable> Recipes;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="商店商品")) TObjectPtr<UDataTable> Prices;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="成长表")) TObjectPtr<UDataTable> Training;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="怪物掉落")) TObjectPtr<UDataTable> Monsters;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="设施升级")) TObjectPtr<UDataTable> Upgrades;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="稀有度")) TObjectPtr<UDataTable> Grades;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="搜索容器")) TMap<FName,TObjectPtr<URaidCache>> Caches;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="允许玩家对战")) bool EnablePvP=true;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="单次玩家伤害上限")) float PlayerDamageCap=32;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="怪物掉落倍率")) float DropScale=1;
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="初始背包")) FIntPoint Pack=FIntPoint(4,4);
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="初始保险箱")) FIntPoint Safe=FIntPoint(1,2);
 UPROPERTY(EditAnywhere,Category="配置",meta=(DisplayName="初始仓库行数")) int32 Rows=8;
 static const URaidDesign* Get();
 static const UCampCommerceSettings* Catalog();
 static const FRaidTraining* Lesson(int32 Index);
 static float Bonus(const TArray<FName>& Marks,FName Key);
 static void Award(TArray<FName>& Marks,FName Key,int32 Delta=1);
 static int32 Level(const TArray<FName>& Marks,FName Key);
 static const FRaidUpgrade* Upgrade(ECampFacility Facility,int32 Level);
 static void Capacity(const TArray<FName>& Marks,UInventoryComponent* Bag,UInventoryComponent* SafeBox);
};
UCLASS()
class WANGYI_API URaidDesignLibrary:public UBlueprintFunctionLibrary
{
 GENERATED_BODY()
public:
 UFUNCTION(BlueprintCallable,Category="编辑器",meta=(DisplayName="校验遗迹玩法配置")) static TArray<FString> AuditRaidDesign();
};
