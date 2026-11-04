// 系统：数据 / 职责：游戏配置数据结构定义，所有游戏数值均从此表读取，不再硬编码 / 信号：无 / 方法：无（纯数据结构） / 依赖：CoreMinimal
// 挂载场景：被 InventoryComponent、SurvivalGameMode、EnemyCharacter 等引用
#pragma once

#include "CoreMinimal.h"
#include "GameConfig.generated.h"

// 敌人配置数据
USTRUCT(BlueprintType)
struct FEnemyConfigData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FName EnemyID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float MoveSpeed = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackDamage = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackRange = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackInterval = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float PerceptionRadius = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	int32 GoldReward = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float SpeedMultiplier = 1.f;
};

// 增益配置数据（商店商品）
USTRUCT(BlueprintType)
struct FBoonData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	FName BoonID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	FName BoonType = NAME_None; // "Speed", "Health", "PickupRange"

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	float Value = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	int32 Price = 50;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	float DurationSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	bool bLimitOncePerRun = true;
};

// 遗物配置数据
USTRUCT(BlueprintType)
struct FRelicData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	FName RelicID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	int32 ExtractionValue = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	float Weight = 1.f;
};

// 宝箱配置数据
UENUM(BlueprintType)
enum class EChestRarity : uint8
{
	Common   UMETA(DisplayName = "Common"),
	Uncommon UMETA(DisplayName = "Uncommon"),
	Rare     UMETA(DisplayName = "Rare"),
	Epic     UMETA(DisplayName = "Epic"),
	Legendary UMETA(DisplayName = "Legendary")
};

USTRUCT(BlueprintType)
struct FChestData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	FName ChestID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	EChestRarity Rarity = EChestRarity::Common;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	int32 GoldReward = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	FName RelicID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	bool bTriggersChain = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	FName ChainGroupID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	bool bIsTrap = false;
};

// 游戏全局配置数据
USTRUCT(BlueprintType)
struct FGameConfigData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	FName ConfigID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float RoundDuration = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float ExitOpenTime = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float ExtractionDuration = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	int32 GoldLimit = 999;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	int32 MaxAliveEnemies = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float SpawnInterval = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float SpawnSpeedMultiplier = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	int32 ShopUpgradePrice = 50;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Game")
	float HealthBoonMaxHealthBonus = 25.f;
};

// 游戏配置管理器：单例，提供全局配置访问
UCLASS()
class WANGYI_API UGameConfig : public UObject
{
	GENERATED_BODY()

public:
	UGameConfig();

	// 获取游戏全局配置
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	FGameConfigData GetGameConfig() const;

	// 获取敌人配置
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	FEnemyConfigData GetEnemyConfig(FName EnemyID) const;

	// 获取增益配置
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	FBoonData GetBoonConfig(FName BoonID) const;

	// 获取遗物配置
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	FRelicData GetRelicConfig(FName RelicID) const;

	// 获取宝箱配置
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	FChestData GetChestConfig(FName ChestID) const;

	// 从 DataTable 加载配置（可选，用于编辑器配置）
	UFUNCTION(BlueprintCallable, Category = "GameConfig")
	void LoadFromDataTable(UDataTable* InGameConfigTable, UDataTable* InEnemyTable, UDataTable* InBoonTable, UDataTable* InRelicTable, UDataTable* InChestTable);

protected:
	FGameConfigData GameConfig;
	TMap<FName, FEnemyConfigData> EnemyConfigs;
	TMap<FName, FBoonData> BoonConfigs;
	TMap<FName, FRelicData> RelicConfigs;
	TMap<FName, FChestData> ChestConfigs;

	bool bLoaded = false;
};
