#pragma once

#include "AbilitySystem/Abilities/GA_WeaponAction.h"
#include "AbilitySystem/ShooterShot.h"
#include "GA_FireWeapon.generated.h"

class UShooterWeaponInstance;

class APawn;
class AShooterWeaponEquipmentActor;
class UAbilityTask_WaitDelay;
class UAbilitySystemComponent;
class UShooterAbilitySystemComponent;
struct FWeaponFireConfig;

UCLASS()
class SHOOTERGAME_API UGA_FireWeapon : public UGA_WeaponAction
{
	GENERATED_BODY()

public:
	UGA_FireWeapon();

	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;

	// One activation per press, with a shared release event.
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	// Stops the repeating fire loop when input is released or canceled.
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	void ProcessShotRequest(const FShooterShotRequest& Request, const UShooterWeaponInstance& Weapon,
		UShooterAbilitySystemComponent& ASC);
	void ReceiveShotSnapshot(const FShooterShotRequest& Request, const FShooterShotSnapshot& Snapshot);
	int32 GetDisplayAmmo(const UShooterWeaponInstance& Weapon) const;

private:
	void PredictShot();
	void FinishDeferredShot();
	void ResolveAndReply(const FShooterShotRequest& Request, const UShooterWeaponInstance& Weapon,
		UShooterAbilitySystemComponent& ASC);
	EShooterShotResult ResolveRequestedShot(const FShooterShotRequest& Request);
	static int32 ReconcileMagazine(const FShooterShotSnapshot& Snapshot, TArray<uint32>& Pending);

	// InstancedPerActor: retained across EndAbility, discarded when the grant is removed.
	uint32 NextShotId = 1;
	TArray<uint32> PendingShots;
	FShooterShotSnapshot LastSnapshot;
	int32 DisplayAmmo = 0;

	// InstancedPerActor may end and reactivate during a synchronous GAS callback.
	uint32 ActivationSerial = 0;
	bool bHasAcceptedShotThisPress = false;

	// Server only. A single received repeat can wait for its item's deadline.
	TOptional<FShooterShotRequest> DeferredShot;
	FTimerHandle DeferredShotTimer;

	// Starts the next delay task for automatic fire.
	void QueueNextShot(float FireInterval);

	// Applies immediate damage from the authoritative view trace; the muzzle is cosmetic.
	void FireHitscanShot(
		APawn* ShooterPawn,
		AShooterWeaponEquipmentActor* EquippedWeaponActor,
		UAbilitySystemComponent* SourceAbilitySystem,
		const FWeaponFireConfig& FireConfig);

	// Sends the fire cue for muzzle flash, sound and local fire feedback.
	void ExecuteFireCue(
		APawn* ShooterPawn,
		AShooterWeaponEquipmentActor* EquippedWeaponActor,
		UAbilitySystemComponent* SourceAbilitySystem,
		const FVector& MuzzleLocation) const;

	// Continues automatic fire using the current weapon config.
	UFUNCTION()
	void HandleRepeatedFire();

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_WaitDelay> FireDelayTask;
};
