// 系统：编辑器工具 / 职责：把 assets/ 下的 FBX 自动导入 UE 并回读校验 / 信号：无 / 方法：Main / 依赖：UAssetImportTask, UFbxImportUI, UnrealEd
// 挂载场景：UnrealEditor-Cmd.exe <project> -run=MJImportModels

#include "Editor/MJImportModelsCommandlet.h"

#if WITH_EDITOR

#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Misc/Paths.h"

namespace MJImportTools
{
	/** 一次导入任务 */
	struct FImportSpec
	{
		const TCHAR* SourceFbx;     // 相对仓库根的 FBX 路径
		const TCHAR* DestPath;      // UE 包路径
		const TCHAR* DestName;      // 资产名
		bool bSkeletal;             // true=骨骼网格(角色)，false=静态网格(武器)
		float UniformScale;         // 统一缩放（MMD 来源的 FBX 通常不是 1）
	};

	/** 跑一次导入，返回导入出来的主资产 */
	UObject* RunImport(const FImportSpec& Spec, const FString& RepoRoot)
	{
		const FString FullFbx = FPaths::ConvertRelativePathToFull(RepoRoot / Spec.SourceFbx);
		if (!FPaths::FileExists(FullFbx))
		{
			UE_LOG(LogTemp, Error, TEXT("[MJImportModels] 找不到源文件: %s"), *FullFbx);
			return nullptr;
		}

		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = FullFbx;
		Task->DestinationPath = Spec.DestPath;
		Task->DestinationName = Spec.DestName;
		Task->bAutomated = true;
		Task->bSave = true;
		Task->bReplaceExisting = true;

		UFbxImportUI* Options = NewObject<UFbxImportUI>();
		Options->bImportMesh = true;
		Options->bImportMaterials = true;
		Options->bImportTextures = true;
		Options->bImportAnimations = false;
		Options->bImportAsSkeletal = Spec.bSkeletal;

		if (Spec.bSkeletal)
		{
			Options->MeshTypeToImport = FBXIT_SkeletalMesh;
			if (Options->SkeletalMeshImportData)
			{
				Options->SkeletalMeshImportData->ImportUniformScale = Spec.UniformScale;
				Options->SkeletalMeshImportData->bConvertScene = true;
				Options->SkeletalMeshImportData->bForceFrontXAxis = true;
			}
		}
		else
		{
			Options->MeshTypeToImport = FBXIT_StaticMesh;
			if (Options->StaticMeshImportData)
			{
				Options->StaticMeshImportData->ImportUniformScale = Spec.UniformScale;
				Options->StaticMeshImportData->bConvertScene = true;
				Options->StaticMeshImportData->bForceFrontXAxis = true;
			}
		}
		Task->Options = Options;

		TArray<UAssetImportTask*> Tasks;
		Tasks.Add(Task);
		FAssetToolsModule::GetModule().Get().ImportAssetTasks(Tasks);

		if (Task->GetObjects().Num() > 0)
		{
			return Task->GetObjects()[0];
		}
		return nullptr;
	}

	/** 打印尺寸与骨骼数——用来判断缩放和朝向对不对 */
	void ReportMesh(UObject* Asset)
	{
		if (USkeletalMesh* Skel = Cast<USkeletalMesh>(Asset))
		{
			const FBoxSphereBounds Bounds = Skel->GetBounds();
			UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 骨骼网格 %s：包围盒 %.0f x %.0f x %.0f cm，骨骼 %d 根"),
				*Skel->GetName(), Bounds.BoxExtent.X * 2, Bounds.BoxExtent.Y * 2, Bounds.BoxExtent.Z * 2,
				Skel->GetRefSkeleton().GetNum());
		}
		else if (UStaticMesh* Static = Cast<UStaticMesh>(Asset))
		{
			const FBoxSphereBounds Bounds = Static->GetBounds();
			UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 静态网格 %s：包围盒 %.0f x %.0f x %.0f cm"),
				*Static->GetName(), Bounds.BoxExtent.X * 2, Bounds.BoxExtent.Y * 2, Bounds.BoxExtent.Z * 2);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[MJImportModels] 导入产物类型未知：%s"), Asset ? *Asset->GetName() : TEXT("<null>"));
		}
	}
}

#endif // WITH_EDITOR（上面是仅编辑器可见的 include 与工具函数）

UMJImportModelsCommandlet::UMJImportModelsCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UMJImportModelsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace MJImportTools;

	// 仓库根：从工程目录往上一级（project/ → 仓库根）
	FString RepoRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT(".."));

	UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 仓库根: %s"), *RepoRoot);

	// 先报告"已经导入过的"资产尺寸——放在导入之前，这样即使后面 AssetTools 崩了，
	// 尺寸数据也已经拿到了（上一轮就是崩在报告之前，白跑一趟）。
	{
		if (USkeletalMesh* Skel = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Charlotte/Charlotte.Charlotte")))
		{
			ReportMesh(Skel);

			// 打印手部相关的骨骼名，用来确认武器该挂到哪根骨头上
			const FReferenceSkeleton& RefSkeleton = Skel->GetRefSkeleton();
			int32 Printed = 0;
			for (int32 i = 0; i < RefSkeleton.GetNum() && Printed < 20; ++i)
			{
				const FString BoneStr = RefSkeleton.GetBoneName(i).ToString();
				if (BoneStr.Contains(TEXT("hand"), ESearchCase::IgnoreCase)
					|| BoneStr.Contains(TEXT("wrist"), ESearchCase::IgnoreCase)
					|| BoneStr.Contains(TEXT("手"), ESearchCase::IgnoreCase))
				{
					UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 手部骨骼候选: %s"), *BoneStr);
					++Printed;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 手部骨骼候选共 %d 个"), Printed);
		}
		if (UStaticMesh* Gun = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Weapons/FrostSniper/FrostSniper.FrostSniper")))
		{
			ReportMesh(Gun);
		}
	}

	// 角色：骨骼网格。缩放先按 1.0 导一次，看日志里的包围盒再决定要不要改。
	const FImportSpec Character = { TEXT("assets/art/characters/Charlotte/charlott.fbx"), TEXT("/Game/Characters/Charlotte"), TEXT("Charlotte"), true, 1.0f };

	// 武器：静态网格（代码里 WeaponMesh 是 UStaticMeshComponent）
	const FImportSpec Weapon = { TEXT("assets/art/weapons/FrostSniper/gun.fbx"), TEXT("/Game/Weapons/FrostSniper"), TEXT("FrostSniper"), false, 1.0f };

	// 顺序有讲究：FAssetToolsModule 在无头命令let 里只能可靠地用一次
	// （第二次 ImportAssetTasks 会撞 SlateApplication 断言），所以先导还没导过的那个。
	if (UObject* WeaponAsset = RunImport(Weapon, RepoRoot))
	{
		ReportMesh(WeaponAsset);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[MJImportModels] 武器导入失败"));
	}

	if (UObject* CharacterAsset = RunImport(Character, RepoRoot))
	{
		ReportMesh(CharacterAsset);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[MJImportModels] 角色导入失败（若已导入过可忽略）"));
	}

	UE_LOG(LogTemp, Display, TEXT("[MJImportModels] 完成。若包围盒高度不是 170~190cm 上下，就是缩放不对，需要调 ImportUniformScale 后重跑"));
#endif
	return 0;
}
