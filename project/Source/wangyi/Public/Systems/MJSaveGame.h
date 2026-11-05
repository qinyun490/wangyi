// 系统：存档 / 职责：跨关卡持久化数据，存档/读取局外累计遗物数、最高分、设置 / 信号：无 / 方法：SaveGame, LoadGame, GetSaveData, SetSaveData / 依赖：USaveGame, UGameplayStatics
// 挂载场景：作为 MJGameInstance 的子系统或独立单例
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "MJSaveGame.generated.h"

/**
 * 跨关卡存档数据。只有存档系统读写此类，模块只收数据不涉及持久化路径。
 */
UCLASS()
class WANGYI_API UMJSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UMJSaveGame() {}

	// 局外累计带出遗物总价值
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Progression")
	int64 TotalExtractedValue = 0;

	// 历史最高得分
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Progression")
	int64 HighestScore = 0;

	// 游戏设置
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MasterVolume = 1.0f;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MouseSensitivity = 1.0f;
};
