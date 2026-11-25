#pragma once

#include "AI/EnemyCharacter.h"
#include "Subsystems/WorldSubsystem.h"
#include "RuinsPatrolGuard.generated.h"

class ARuinsPatrolPoint;
class UAnimSequence;
class UBehaviorTree;
class ASurvivalGameMode;

UCLASS()
class WANGYI_API URuinsEncounterState : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    // Dead route slots stay dead across level streaming. Living slots may reload.
    TSet<FString> DefeatedSlots;
};

UENUM(BlueprintType)
enum class ERuinsGuardState : uint8 { Patrol, Dormant, Chasing, Attacking, Returning, Stopped };

UCLASS(Blueprintable)
class WANGYI_API ARuinsPatrolGuard : public AEnemyCharacter
{
    GENERATED_BODY()
public:
    ARuinsPatrolGuard();
    static int32 Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass,
        ASurvivalGameMode* Mode, int32 SpawnBudget = 2, int32 LevelLimit = 16,
        const TArray<FName>& AmbushRoutes = {});
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void Died() override;
    virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
        AController* EventInstigator, AActor* DamageCauser) override;
    ARuinsPatrolPoint* GetPatrolTarget() const;
    void AdvancePatrolTarget();
    void ConfigureEncounter(bool bInAmbush, bool bInElite);
    void UpdateEncounter(float DeltaSeconds, ASurvivalGameMode* Mode);
    bool CanSeeTarget(const ACombatCharacter* Target, float Radius) const;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter") bool bAmbush = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter") bool bElite = false;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0")) float DetectionRadius = 800.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0")) float AmbushRadius = 350.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="1")) float LeashRadius = 2200.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="1")) float ChaseSpeed = 360.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0")) float MeleeDamage = 12.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="1")) float MeleeRange = 150.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0.1")) float AttackWindup = .45f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0.1")) float AttackInterval = 1.5f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0.1")) float LostSightSeconds = 3.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(ClampMin="0.5")) float StuckSeconds = 2.f;
    UPROPERTY(BlueprintReadOnly, Category="Encounter") ERuinsGuardState EncounterState = ERuinsGuardState::Patrol;
    UPROPERTY(BlueprintReadOnly, Category="Encounter") int32 RecoveryCount = 0;
    UPROPERTY(BlueprintReadOnly, Category="Encounter") bool bAwakened = false;
    UPROPERTY(BlueprintReadOnly, Category="Encounter") FString SpawnSlot;
    UFUNCTION(BlueprintImplementableEvent, Category="Encounter") void OnAttackStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="Encounter") void OnAwakened();

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<UBehaviorTree> PatrolTree;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<USkeletalMesh> MonsterMesh;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<UAnimSequence> WalkAnimation;
private:
    UPROPERTY() TArray<TObjectPtr<ARuinsPatrolPoint>> Points;
    int32 NextPoint = 0;
    int32 Direction = 1;
    bool bEncounterConfigured = false;
    bool bEliteApplied = false;
    bool bCombatOwnsMovement = false;
    FVector HomeLocation = FVector::ZeroVector;
    FVector LastSeenLocation = FVector::ZeroVector;
    FVector ProgressLocation = FVector::ZeroVector;
    float PatrolSpeed = 145.f;
    float LostSightTime = 0.f;
    float MoveRequestTime = 0.f;
    float StuckTime = 0.f;
    float Cooldown = 0.f;
    float WindupRemaining = 0.f;
    int32 ConsecutiveRecoveries = 0;
    void SetEncounterState(ERuinsGuardState NewState);
    void UpdateProgress(float DeltaSeconds, bool bWantsMovement);
};
