// 系统：存档 / 职责：存档系统唯一出口，负责存档/读取持久化数据，模块只收路径参数 / 信号：OnSaveLoaded, OnSaveSaved / 方法：LoadSave, SaveGame, GetSaveGame / 依赖：UMJSaveGame, USaveGame
// 挂载场景：由 MJGameInstance 持有，作为子对象
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "MJSaveSystem.generated.h"

// 事件：存档加载完成
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveLoaded);

// 事件：存档保存完成
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSaveSaved);

class UMJSaveGame;
class UMJGameInstance;

UCLASS()
class WANGYI_API UMJSaveSystem : public UObject
{
	GENERATED_BODY()

public:
	UMJSaveSystem();

	// 初始化，必须在 GameInstance 创建后调用
	void Initialize(UMJGameInstance* InGameInstance);

	// 加载存档，不存在则创建新存档
	void LoadSave();

	// 将当前存档写入磁盘
	void SaveGame();

	// 获取存档数据指针（供外部读取/修改）
	UMJSaveGame* GetSaveGame() const { return SaveGameData; }

	// 存档插槽名称
	UPROPERTY(EditDefaultsOnly, Category = "Save")
	FString SaveSlotName = TEXT("MJSaveSlot");

	// 存档用户索引
	UPROPERTY(EditDefaultsOnly, Category = "Save")
	int32 UserIndex = 0;

	// 事件：存档加载完成
	UPROPERTY(BlueprintAssignable, Category = "Save")
	FOnSaveLoaded OnSaveLoaded;

	// 事件：存档保存完成
	UPROPERTY(BlueprintAssignable, Category = "Save")
	FOnSaveSaved OnSaveSaved;

private:
	UMJGameInstance* GameInstance = nullptr;
	UMJSaveGame* SaveGameData = nullptr;
};
