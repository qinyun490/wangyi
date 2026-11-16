// 系统：编辑器工具 / 职责：见头文件（生成 5 型怪的 DA_Enemy_* 与 DA_AI_* 并回读校验）/ 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件

#include "Editor/MJCreateEnemyDataCommandlet.h"

#if WITH_EDITOR

#include "AI/AIDataAsset.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Data/MJEnemyTypes.h"
#include "Data/UEnemyData.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_Shooting.h"

namespace MJEnemyDataTools
{
	const TCHAR* const DataFolder = TEXT("/Game/Data");

	template<typename TAsset>
	TAsset* CreateAsset(const FString& AssetName)
	{
		const FString FullPath = FString(DataFolder) / AssetName;
		UPackage* Package = CreatePackage(*FullPath);
		if (!Package)
		{
			return nullptr;
		}

		TAsset* Asset = NewObject<TAsset>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		if (Asset)
		{
			FAssetRegistryModule::AssetCreated(Asset);
			Package->MarkPackageDirty();
		}
		return Asset;
	}

	bool SaveAsset(UObject* Asset)
	{
		if (!Asset)
		{
			return false;
		}

		UPackage* Package = Asset->GetOutermost();
		const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		// 首次运行时 /Game/Data 目录还不存在，先建出来
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FileName), true);

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;

		return UPackage::SavePackage(Package, Asset, *FileName, SaveArgs);
	}

	/** 一型怪的全部数值。改数值只改这张表——数值口径来自 03_文件框架设计.md §3.6.4 与各子类构造函数。 */
	struct FTypeSpec
	{
		const TCHAR* Type;
		EEnemyRole Role;
		bool bRanged;        // 决定武器类（近战=剑 / 远程=弩）
		bool bCanAttack;     // 支援型为 false：需求口径是"队尾吹号、不主动攻击"，不持有武器
		float MaxHealth;
		float MoveSpeed;
		int32 GoldReward;
		EArmorLevel HeadArmor;
		EArmorLevel TorsoArmor;
		EArmorLevel LimbArmor;
		float SightRadius;
		float HearingRadius;
		float AttackRange;
		float AimErrorDegrees;
		float AimOffsetRefreshInterval;
		float ReactionTime;
		int32 BurstShots;
		float BurstInterval;
	};

	const FTypeSpec Specs[] =
	{
		// 基础型：数量最多、视力近听力强、无甲、剑近战
		{ TEXT("Basic"),   EEnemyRole::Basic,     false, true,  60.f, 420.f,  8,
		  EArmorLevel::None,  EArmorLevel::None,  EArmorLevel::None,
		  600.f, 1200.f, 150.f,  6.f, 1.2f, 0.30f, 2, 1.2f },

		// 远程型：视力很远听力差、躯干轻甲、弩、首发即射
		{ TEXT("Ranged"),  EEnemyRole::Ranged,    true,  true,  55.f, 380.f, 10,
		  EArmorLevel::None,  EArmorLevel::Light, EArmorLevel::None,
		  1800.f, 300.f, 1200.f, 2.f, 0.8f, 0.15f, 3, 1.0f },

		// 支援型：队尾、不攻击、视听都强（得先自己看见玩家，号角才共享得出位置）
		{ TEXT("Support"), EEnemyRole::Support,   false, false, 50.f, 400.f, 15,
		  EArmorLevel::None,  EArmorLevel::None,  EArmorLevel::None,
		  2000.f, 1600.f, 0.f,   8.f, 1.5f, 0.50f, 1, 2.0f },

		// 侦察型：移速最快、弓、射信号箭后突进
		{ TEXT("Scout"),   EEnemyRole::Scout,     true,  true,  65.f, 600.f, 12,
		  EArmorLevel::None,  EArmorLevel::None,  EArmorLevel::None,
		  1700.f, 1300.f, 900.f, 3.f, 0.7f, 0.20f, 2, 0.8f },

		// 强力型：血厚慢速视听极差、各部位护甲不同（躯干重甲打不穿、头部轻甲可破）、长剑
		{ TEXT("Heavy"),   EEnemyRole::HeavyMelee, false, true, 400.f, 220.f, 45,
		  EArmorLevel::Light, EArmorLevel::Heavy, EArmorLevel::Medium,
		  300.f, 200.f, 200.f,   4.f, 1.5f, 0.45f, 1, 1.8f },
	};
}

#endif // WITH_EDITOR

UMJCreateEnemyDataCommandlet::UMJCreateEnemyDataCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UMJCreateEnemyDataCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace MJEnemyDataTools;

	UE_LOG(LogTemp, Display, TEXT("[MJCreateEnemyData] 生成敌人数据资产 -> %s"), DataFolder);

	int32 Created = 0;
	for (const FTypeSpec& Spec : Specs)
	{
		// ---------------- 1) AI 参数 ----------------
		const FString AIName = FString::Printf(TEXT("DA_AI_%s"), Spec.Type);
		UAIDataAsset* AIAsset = CreateAsset<UAIDataAsset>(AIName);
		if (!AIAsset)
		{
			UE_LOG(LogTemp, Error, TEXT("[MJCreateEnemyData] %s 创建失败"), *AIName);
			return 1;
		}
		AIAsset->AimErrorDegrees = Spec.AimErrorDegrees;
		AIAsset->AimOffsetRefreshInterval = Spec.AimOffsetRefreshInterval;
		AIAsset->ReactionTime = Spec.ReactionTime;
		AIAsset->BurstShots = Spec.BurstShots;
		AIAsset->BurstInterval = Spec.BurstInterval;
		SaveAsset(AIAsset);

		// ---------------- 2) 数值 ----------------
		const FString Name = FString::Printf(TEXT("DA_Enemy_%s"), Spec.Type);
		UEnemyData* Data = CreateAsset<UEnemyData>(Name);
		if (!Data)
		{
			UE_LOG(LogTemp, Error, TEXT("[MJCreateEnemyData] %s 创建失败"), *Name);
			return 1;
		}

		Data->EnemyID = FName(Spec.Type);
		Data->Role = Spec.Role;
		Data->MaxHealth = Spec.MaxHealth;
		Data->MoveSpeed = Spec.MoveSpeed;
		Data->GoldReward = Spec.GoldReward;
		Data->HeadArmor = Spec.HeadArmor;
		Data->TorsoArmor = Spec.TorsoArmor;
		Data->LimbArmor = Spec.LimbArmor;
		Data->SightRadius = Spec.SightRadius;
		Data->HearingRadius = Spec.HearingRadius;
		Data->AttackRange = Spec.AttackRange;
		Data->AIAsset = AIAsset;
		if (Spec.bCanAttack)
		{
			Data->WeaponClass = Spec.bRanged ? AWeapon_Shooting::StaticClass() : AWeapon_Melee::StaticClass();
		}
		SaveAsset(Data);

		++Created;
		UE_LOG(LogTemp, Display, TEXT("[MJCreateEnemyData] %s：血%.0f 速%.0f 视%.0f 听%.0f 距%.0f"),
			*Name, Data->MaxHealth, Data->MoveSpeed, Data->SightRadius, Data->HearingRadius, Data->AttackRange);
	}

	// ---------------- 3) 回读校验 ----------------
	UE_LOG(LogTemp, Display, TEXT("[MJCreateEnemyData] 回读校验："));
	for (const FTypeSpec& Spec : Specs)
	{
		const FString Path = FString(DataFolder) / FString::Printf(TEXT("DA_Enemy_%s.DA_Enemy_%s"), Spec.Type, Spec.Type);
		const UEnemyData* Reloaded = LoadObject<UEnemyData>(nullptr, *Path);
		if (!Reloaded)
		{
			UE_LOG(LogTemp, Error, TEXT("[MJCreateEnemyData] 回读失败：%s"), *Path);
			return 1;
		}

		UE_LOG(LogTemp, Display, TEXT("[MJCreateEnemyData] %s -> 武器 %s / AI %s / 头%s 躯干%s 四肢%s"),
			Spec.Type,
			Reloaded->WeaponClass ? *Reloaded->WeaponClass->GetName() : TEXT("<无>"),
			Reloaded->AIAsset ? *Reloaded->AIAsset->GetName() : TEXT("<无>"),
			*GetArmorLevelText(Reloaded->HeadArmor).ToString(),
			*GetArmorLevelText(Reloaded->TorsoArmor).ToString(),
			*GetArmorLevelText(Reloaded->LimbArmor).ToString());
	}

	UE_LOG(LogTemp, Display, TEXT("[MJCreateEnemyData] 完成：%d 型 × (数值+AI)"), Created);
#endif
	return 0;
}
