// 系统：编辑器工具 / 职责：一键生成怪物的行为树资产 BT_MJEnemy 与黑板资产 BB_MJEnemy，并回读校验结构 / 信号：无 / 方法：Main / 依赖：UBlackboardData, UBehaviorTree, 本项目 AI 节点
// 挂载场景：UnrealEditor-Cmd.exe <project> -run=MJCreateAIAssets

#include "Editor/MJCreateAIAssetsCommandlet.h"

#if WITH_EDITOR

#include "AI/BTDecorator_HasEnemy.h"
#include "AI/BTDecorator_HasLastLocation.h"
#include "AI/BTService_MJTarget.h"
#include "AI/BTTaskNode_Fire.h"
#include "AI/BTTaskNode_Look.h"
#include "AI/BTTaskNode_Move.h"
#include "AI/BTTaskNode_MoveToLast.h"
#include "AI/BTTaskNode_Patrol.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace MJAITools
{
	const TCHAR* const AIFolder = TEXT("/Game/AI");
	const TCHAR* const BlackboardName = TEXT("BB_MJEnemy");
	const TCHAR* const BehaviorTreeName = TEXT("BT_MJEnemy");

	/** 建包 + 建资产对象 + 向资产注册表登记 */
	template<typename TAsset>
	TAsset* CreateAsset(const FString& FolderPath, const FString& AssetName)
	{
		const FString FullPath = FolderPath / AssetName;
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

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;

		return UPackage::SavePackage(Package, Asset, *FileName, SaveArgs);
	}

	/** 给一个子分支挂装饰器（单个装饰器用 Test 逻辑即可） */
	template<typename TDecorator>
	TDecorator* AddDecorator(FBTCompositeChild& Child, UObject* Outer)
	{
		TDecorator* Decorator = NewObject<TDecorator>(Outer, NAME_None, RF_Transactional);
		if (Decorator)
		{
			Child.Decorators.Add(Decorator);
			Child.DecoratorOps.Add(FBTDecoratorLogic(EBTDecoratorLogic::Test, 0));
		}
		return Decorator;
	}

	/** 往复合节点上挂一个子任务 */
	template<typename TTask>
	TTask* AddTaskChild(UBTCompositeNode* Parent, UObject* Outer)
	{
		TTask* Task = NewObject<TTask>(Outer, NAME_None, RF_Transactional);
		if (Task)
		{
			FBTCompositeChild& Child = Parent->Children.AddDefaulted_GetRef();
			Child.ChildTask = Task;
		}
		return Task;
	}

	/** 往复合节点上挂一个子复合节点 */
	template<typename TComposite>
	TComposite* AddCompositeChild(UBTCompositeNode* Parent, UObject* Outer)
	{
		TComposite* Composite = NewObject<TComposite>(Outer, NAME_None, RF_Transactional);
		if (Composite)
		{
			FBTCompositeChild& Child = Parent->Children.AddDefaulted_GetRef();
			Child.ChildComposite = Composite;
		}
		return Composite;
	}

	/** 回读校验：把树结构打到日志里，确认资产能正确反序列化 */
	void DumpTree(const UBTNode* Node, int32 Depth)
	{
		if (!Node)
		{
			return;
		}

		const FString Indent = FString::ChrN(Depth * 2, TEXT(' '));
		UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] %s- %s"), *Indent, *Node->GetNodeName());

		if (const UBTCompositeNode* Composite = Cast<const UBTCompositeNode>(Node))
		{
			for (const TObjectPtr<UBTService>& Service : Composite->Services)
			{
				UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] %s  [Service] %s"),
					*Indent, Service ? *Service->GetNodeName() : TEXT("<null>"));
			}

			for (const FBTCompositeChild& Child : Composite->Children)
			{
				for (const TObjectPtr<UBTDecorator>& Decorator : Child.Decorators)
				{
					UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] %s  [Decorator] %s"),
						*Indent, Decorator ? *Decorator->GetNodeName() : TEXT("<null>"));
				}

				if (Child.ChildComposite)
				{
					DumpTree(Child.ChildComposite, Depth + 1);
				}
				else if (Child.ChildTask)
				{
					DumpTree(Child.ChildTask, Depth + 1);
				}
			}
		}
	}
}

#endif // WITH_EDITOR（上面是仅编辑器可见的 include 与工具函数）

UMJCreateAIAssetsCommandlet::UMJCreateAIAssetsCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UMJCreateAIAssetsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace MJAITools;

	UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] 开始生成 AI 资产 -> %s"), AIFolder);

	// ---------------- 1) 黑板 BB_MJEnemy ----------------
	UBlackboardData* Blackboard = CreateAsset<UBlackboardData>(AIFolder, BlackboardName);
	if (!Blackboard)
	{
		UE_LOG(LogTemp, Error, TEXT("[MJCreateAIAssets] 黑板创建失败"));
		return 1;
	}

	// UpdatePersistentKey 会按需新建键并返回键类型对象供进一步配置
	if (UBlackboardKeyType_Object* TargetKey = Blackboard->UpdatePersistentKey<UBlackboardKeyType_Object>(TEXT("TargetActor")))
	{
		// 目标限定为 Actor，避免策划在编辑器里选到奇怪的类型
		if (FClassProperty* BaseClassProp = FindFProperty<FClassProperty>(UBlackboardKeyType_Object::StaticClass(), TEXT("BaseClass")))
		{
			BaseClassProp->SetPropertyValue_InContainer(TargetKey, AActor::StaticClass());
		}
	}
	Blackboard->UpdatePersistentKey<UBlackboardKeyType_Bool>(TEXT("HasTarget"));
	Blackboard->UpdatePersistentKey<UBlackboardKeyType_Vector>(TEXT("LastKnownLocation"));
	Blackboard->UpdatePersistentKey<UBlackboardKeyType_Bool>(TEXT("HasLastKnownLocation"));

	UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] 黑板键 %d 个"), Blackboard->GetKeys().Num());
	SaveAsset(Blackboard);

	// ---------------- 2) 行为树 BT_MJEnemy ----------------
	UBehaviorTree* BehaviorTree = CreateAsset<UBehaviorTree>(AIFolder, BehaviorTreeName);
	if (!BehaviorTree)
	{
		UE_LOG(LogTemp, Error, TEXT("[MJCreateAIAssets] 行为树创建失败"));
		return 1;
	}
	BehaviorTree->BlackboardAsset = Blackboard;

	// 支持重复运行：把旧树挪到临时包，避免残留节点被一起序列化进资产
	if (UBTCompositeNode* OldRoot = BehaviorTree->RootNode)
	{
		OldRoot->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		BehaviorTree->RootNode = nullptr;
	}

	// 根：Selector —— 战斗 > 警戒 > 巡逻，从上往下第一个成立的分支执行
	UBTComposite_Selector* Root = NewObject<UBTComposite_Selector>(BehaviorTree, NAME_None, RF_Transactional);
	BehaviorTree->RootNode = Root;

	// 根上挂感知同步服务，每 0.1 秒把感知结果写进黑板
	if (UBTService_MJTarget* TargetService = NewObject<UBTService_MJTarget>(BehaviorTree, NAME_None, RF_Transactional))
	{
		Root->Services.Add(TargetService);
	}

	// --- 分支 1：战斗（追击 + 攻击）---
	UBTComposite_Sequence* Combat = AddCompositeChild<UBTComposite_Sequence>(Root, BehaviorTree);
	if (Combat)
	{
		FBTCompositeChild& CombatChild = Root->Children.Last();
		AddDecorator<UBTDecorator_HasEnemy>(CombatChild, BehaviorTree);

		// 先瞄准，再贴近，最后点射；狂暴化（强化怪）只改数据参数，不改树
		AddTaskChild<UBTTaskNode_Look>(Combat, BehaviorTree);
		AddTaskChild<UBTTaskNode_Move>(Combat, BehaviorTree);
		AddTaskChild<UBTTaskNode_Fire>(Combat, BehaviorTree);
	}

	// --- 分支 2：警戒（去目标最后出现的位置搜一遍）---
	UBTComposite_Sequence* Alert = AddCompositeChild<UBTComposite_Sequence>(Root, BehaviorTree);
	if (Alert)
	{
		FBTCompositeChild& AlertChild = Root->Children.Last();
		AddDecorator<UBTDecorator_HasLastLocation>(AlertChild, BehaviorTree);

		AddTaskChild<UBTTaskNode_MoveToLast>(Alert, BehaviorTree);
	}

	// --- 分支 3：巡逻（兜底）---
	AddTaskChild<UBTTaskNode_Patrol>(Root, BehaviorTree);

	SaveAsset(BehaviorTree);

	// ---------------- 3) 回读校验 ----------------
	UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] 回读校验 BT_MJEnemy 结构："));
	const UBehaviorTree* Reloaded = LoadObject<UBehaviorTree>(nullptr, *(FString(AIFolder) / BehaviorTreeName + TEXT(".") + BehaviorTreeName));
	if (!Reloaded)
	{
		UE_LOG(LogTemp, Error, TEXT("[MJCreateAIAssets] 回读失败"));
		return 1;
	}

	UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] 黑板引用: %s"),
		Reloaded->BlackboardAsset ? *Reloaded->BlackboardAsset->GetName() : TEXT("<null>"));
	DumpTree(Reloaded->RootNode, 0);

	UE_LOG(LogTemp, Display, TEXT("[MJCreateAIAssets] 完成"));
#endif
	return 0;
}
