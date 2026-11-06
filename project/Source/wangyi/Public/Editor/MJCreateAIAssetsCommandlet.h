// 系统：编辑器工具 / 职责：一键生成怪物的行为树资产 BT_MJEnemy 与黑板资产 BB_MJEnemy，并回读校验结构 / 信号：无 / 方法：Main / 依赖：UBlackboardData, UBehaviorTree, 本项目 AI 节点
// 挂载场景：UnrealEditor-Cmd.exe <project> -run=MJCreateAIAssets
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MJCreateAIAssetsCommandlet.generated.h"

/**
 * 生成 AI 资产的编辑器命令let。
 * 用法：UnrealEditor-Cmd.exe <project>.uproject -run=MJCreateAIAssets -unattended -nopause -nullrhi
 *
 * 为什么要工具化：BT/BB 是二进制资产，手写不了；用脚本生成可以随代码一起进版本库，
 * 改结构时重跑一次即可，不用在编辑器里一个个拖节点。
 * 生成后仍然可以在编辑器里自由调整（再次运行会覆盖，注意别覆盖策划的手改）。
 */
UCLASS()
class WANGYI_API UMJCreateAIAssetsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMJCreateAIAssetsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
