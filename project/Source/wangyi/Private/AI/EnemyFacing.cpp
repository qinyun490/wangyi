// 系统：AI / 职责：怪物朝向策略——移动时面朝速度方向（bOrientRotationToMovement）、战斗中改面朝目标（不许背对玩家绕圈）、开火前显式转体 / 信号：无 / 方法：ApplyMovementFacingDefaults, UpdateCombatFacing, FaceTargetYaw / 依赖：AEnemyCharacter, UCharacterMovementComponent, AController
// 挂载场景：构造函数调 ApplyMovementFacingDefaults；AEnemyCharacter::Tick 每帧调 UpdateCombatFacing；BTTaskNode_Fire 开火前调 FaceTargetYaw
//
// 为什么要单独一层（2026-12-10，L0："刷新出的巡逻队怪物朝向和走路的方向不同，调整他们的朝向保证是面朝
// 移动方向同时视野范围也朝着移动方向"）：
//   之前 ACharacter 的两个旋转开关**都是 false**（bUseControllerRotationYaw=false 是 ACharacter 默认，
//   CharacterMovement 的 bOrientRotationToMovement 默认也是 false），于是：
//     · 真实移动（MoveTo + 路径跟随）完全不改角色 Rotation → 怪侧着身子沿墙滑行；
//     · 视线感知（AISenseConfig_Sight）以角色前向为锥心 → 视野也不朝着前进方向。
//   修法是把"面朝速度方向"打开；但战斗中必须临时关掉（改面朝目标），
//   否则追人的怪会一边贴向玩家一边被速度方向带着**背对玩家绕圈**，近战 120° 判定也会打空。

#include "AI/EnemyCharacter.h"

#include "AI/RuinsPatrolPoint.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

void AEnemyCharacter::ApplyMovementFacingDefaults()
{
	// 角色本体不跟控制器朝向走：朝向由下面的两条策略决定（速度方向 / 战斗目标）
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	// ① 真实移动时面朝速度方向（这条是"侧着身子滑行"的直接修法）
	Move->bOrientRotationToMovement = true;
	Move->bUseControllerDesiredRotation = false;
	// 360~540 度/秒：转身看得出过程，又不会在拐角处拖出一大圈
	Move->RotationRate = FRotator(0.f, FMath::Clamp(TurnRateYaw, 90.f, 1080.f), 0.f);

	// ② 台阶容错（Bug2）：默认 45cm 的 MaxStepHeight 过不了常见的 40cm 踏步，
	//    真机上就是"走到楼梯前顶住不动"。65cm 能一脚迈上去，同时不会跨过正常墙体。
	const float Step = FMath::Max(0.f, StepHeightCm);
	Move->MaxStepHeight = Step;
	Move->bCanWalkOffLedges = true;
	// 导航侧同步：AgentStepHeight 参与 NavAgentProps 的匹配（FNavAgentProperties::GetTypeHash），
	// 不同步的话"移动组件能迈上去"与"寻路认为迈不上去"会各说各话。
	Move->NavAgentProps.AgentStepHeight = Step;
}

void AEnemyCharacter::UpdateCombatFacing(float DeltaTime)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	// 调度器直驱行进：位置与朝向都由调度器按路径段方向写入，这里不插手（避免两套转向打架）
	if (IsSchedulerDriven())
	{
		return;
	}

	// 转身节流 + 死区（2026-12-10 实测追加，**性能关键**）：
	// 每帧对 43 只怪 SetActorRotation 会把胶囊的世界变换一直标脏，而胶囊默认参与导航
	// （bCanEverAffectNavigation），于是每帧都在弄脏 nav octree —— 这张图的导航是 25~31 万
	// 三角面烤出来的，实测帧均值从 20~50ms 涨到 100~160ms。两条限制：
	//   · 死区 2°：转到位就彻底停手（收敛后是零开销，而不是永远在逼近）；
	//   · 10Hz 节流：转身过程中也不每帧写，积累的 DeltaTime 交给 RInterpTo，转角一样准。
	FacingAccumulator += DeltaTime;
	if (FacingAccumulator < 0.1f)
	{
		return;
	}
	const float FacingStep = FacingAccumulator;
	FacingAccumulator = 0.f;

	AActor* Target = CurrentEnemy.Get();
	const bool bCombatFacing = IsValid(Target) && Health > 0.f && !IsDying();

	// 战斗中：交出"面朝速度方向"，改成面朝目标；脱战立刻还回去。
	// 只在状态变化时写组件，避免每帧无意义地改属性（改属性会触发网络/同步脏标记）。
	if (Move->bOrientRotationToMovement == bCombatFacing)
	{
		Move->bOrientRotationToMovement = !bCombatFacing;
	}
	if (!bCombatFacing)
	{
		// 非战斗：正常情况下由组件"面朝速度方向"负责。但**想走却走不动**时（顶墙 / 顶台阶 /
		// 被同伴堵住）速度≈0，组件不会转身，朝向就永久停在出生那一刻 —— 观感正是"侧着身子
		// 顶着楼梯滑行"（真机截图）。这时按**意图方向**（当前巡逻路点）缓慢对齐：
		// 队伍看起来是"正对着台阶在使劲"，视野锥也朝着它要去的地方，而不是斜着。
		//
		// 这里**不排除**被 AI 移动 LOD 冻结（MOVE_None）的情况（2026-12-10 修）：
		// 一支队伍只要有一个队员在战斗，编队调度器的冻结推进就会整队跳过（它按"队伍是否在战"判），
		// 于是被冻住的队头既没有人推、也没有人转 —— 朝向就永远停在 0°。
		// 让每只怪自己按路点对齐，这条路径就与"调度器有没有推进这支队伍"无关了。
		//
		// 还有一个关键细节（2026-12-10 实测）：顶墙时速度不是 0，而是"以几厘米/秒在滑"。
		// 组件的 PhysicsRotation 只要速度非 0 就会按速度方向硬转（RotationRate 480°/s），
		// 于是它每帧都把我这边的对齐结果掰回去 —— 实测夹角稳定停在 60~80° 不收敛。
		// 所以"顶住"期间必须**暂时接管**：关掉 bOrientRotationToMovement，让本函数独占 Yaw。
		const float Speed2D = GetVelocity().Size2D();
		const bool bStalled = Speed2D < 30.f;
		if (Move->bOrientRotationToMovement == bStalled)
		{
			Move->bOrientRotationToMovement = !bStalled;
		}
		if (bStalled)
		{
			if (const ARuinsPatrolPoint* Next = GetPatrolTarget())
			{
				const FVector ToNext = Next->GetActorLocation() - GetActorLocation();
				if (ToNext.SizeSquared2D() > 1.f)
				{
					ApplyYawTowards(ToNext.Rotation().Yaw, FacingStep);
				}
			}
		}
		return;
	}

	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	if (ToTarget.SizeSquared2D() < 1.f)
	{
		return;
	}

	// 只改 Yaw：低头/仰头交给动画与瞄准偏移，身体保持竖直
	const FRotator Desired(0.f, ToTarget.Rotation().Yaw, 0.f);
	ApplyYawTowards(Desired.Yaw, FacingStep);
	if (AController* OwnerController = GetController())
	{
		OwnerController->SetControlRotation(Desired);
	}
}

void AEnemyCharacter::ApplyYawTowards(float TargetYaw, float Step)
{
	// 死区：已经够正就别再写世界变换（转向到位后的稳态开销必须是 0）
	const float YawError = FMath::Abs(FRotator::NormalizeAxis(TargetYaw - GetActorRotation().Yaw));
	if (YawError < FacingDeadZoneDegrees || Step <= 0.f)
	{
		return;
	}
	const FRotator Desired(0.f, TargetYaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, Step,
		FMath::Max(0.1f, CombatFacingInterpSpeed)));
}

void AEnemyCharacter::FaceTargetYaw(AActor* Target)
{
	if (!IsValid(Target))
	{
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	if (ToTarget.SizeSquared2D() < 1.f)
	{
		return;
	}
	// 开火这一下必须**当面**朝目标：子弹是按"到目标的向量"飞的，但枪口/受击表现和
	// 身前判定都看角色前向；转体只改 Yaw，不会影响已经算好的 AimDirection。
	const FRotator Facing(0.f, ToTarget.Rotation().Yaw, 0.f);
	SetActorRotation(Facing);
	if (AController* OwnerController = GetController())
	{
		OwnerController->SetControlRotation(Facing);
	}
}
