// 系统：编辑器工具 / 职责：把 assets/ 下的 FBX 源文件自动导入 UE（角色=骨骼网格、武器=静态网格），并回读校验尺寸与骨骼数 / 信号：无 / 方法：Main / 依赖：UAssetImportTask, UFbxImportUI, UnrealEd
// 挂载场景：UnrealEditor-Cmd.exe <project> -run=MJImportModels
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MJImportModelsCommandlet.generated.h"

/**
 * 模型导入命令let。
 * 用法：UnrealEditor-Cmd.exe <project>.uproject -run=MJImportModels -unattended -nopause -nullrhi
 *
 * 为什么要工具化：手动拖 FBX 每次都要点一堆导入选项（缩放/朝向/骨骼），
 * 而且换模型时得重来一遍。写成命令let 就是一条命令、结果可复现。
 * 导入后会把网格尺寸与骨骼数打到日志，用来判断缩放对不对（人形应该在 180cm 上下）。
 */
UCLASS()
class WANGYI_API UMJImportModelsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMJImportModelsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
