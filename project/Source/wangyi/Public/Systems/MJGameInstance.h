// 系统：游戏 / 职责：跨关卡全局数据（局外累计遗物数、最高分、设置），持有存档系统 / 信号：无 / 方法：GetSaveSystem, GetTotalExtractedValue, SetTotalExtractedValue, GetHighestScore, SetHighestScore, RequestSave / 依赖：UGameInstance, UMJSaveSystem, UMJSaveGame
// 挂载场景：项目设置中的 GameInstance 类
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "MJGameInstance.generated.h"

class UMJSaveSystem;
class UMJSaveGame;

UCLASS()
class WANGYI_API UMJGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UMJGameInstance();

	// 获取存档系统
	UFUNCTION(BlueprintCallable, Category = "Save")
	UMJSaveSystem* GetSaveSystem() const { return SaveSystem; }

	// 局外累计带出遗物总价值（跨关卡持久化）
	UFUNCTION(BlueprintCallable, Category = "Progression")
	int64 GetTotalExtractedValue() const;

	// 设置局外累计带出遗物总价值并触发存档
	UFUNCTION(BlueprintCallable, Category = "Progression")
	void SetTotalExtractedValue(int64 Value);

	// 历史最高得分（跨关卡持久化）
	UFUNCTION(BlueprintCallable, Category = "Progression")
	int64 GetHighestScore() const;

	// 设置历史最高得分并触发存档
	UFUNCTION(BlueprintCallable, Category = "Progression")
	void SetHighestScore(int64 Value);

	// 请求立即写入磁盘
	UFUNCTION(BlueprintCallable, Category = "Save")
	void RequestSave();

protected:
	// 开始游戏时初始化存档系统并加载存档
	virtual void Init() override;

	// 存档系统（子对象，随 GameInstance 生命周期独立存在）
	UPROPERTY()
	UMJSaveSystem* SaveSystem;

	// 存档数据快照（供快速读取，写入后同步到磁盘）
	int64 CachedTotalExtractedValue = 0;
	int64 CachedHighestScore = 0;
};
