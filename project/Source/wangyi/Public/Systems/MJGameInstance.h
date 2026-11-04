// 系统：游戏 / 职责：跨关卡全局数据，存储局外累计遗物数、最高分、设置等 / 信号：无 / 方法：无（数据容器）/ 依赖：UGameInstance
// 挂载场景：项目设置中的 GameInstance 类
// 系统：游戏 / 职责：跨关卡全局数据，存储局外累计遗物数、最高分、设置 / 信号：无 / 方法：无（数据容器）/ 依赖：UGameInstance
// 挂载场景：项目设置中的 GameInstance 类
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "MJGameInstance.generated.h"

/**
 * 跨关卡全局数据实例。只有 GameInstance 能跨关卡存活，
 * 用于存储"局外养成"数据（累计带出遗物数、最高分等）。
 */
UCLASS()
class WANGYI_API UMJGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UMJGameInstance();

	// 局外累计带出遗物总价值（由存档系统读写，此处仅声明）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Progression")
	int64 TotalExtractedValue = 0;

	// 历史最高得分（由存档系统读写，此处仅声明）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Progression")
	int64 HighestScore = 0;

	// 游戏设置（音量、灵敏度等，策划/运行期可调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MasterVolume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MouseSensitivity = 1.0f;
};
