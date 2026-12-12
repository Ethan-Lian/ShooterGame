#pragma once

#include "Abilities/GameplayAbility.h"
#include "GA_FireWeapon.generated.h"

class APawn;
class AShooterWeaponEquipmentActor;
class UAbilityTask_WaitDelay;
class UAbilitySystemComponent;
class UGameplayEffect;
struct FWeaponFireConfig;

UCLASS()
class SHOOTERGAME_API UGA_FireWeapon : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_FireWeapon();

	// Starts the server-authoritative automatic fire loop.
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

private:
	// Commits optional fire cost/cooldown before one shot leaves the weapon.
	bool CommitFireShot();

	// Validates the avatar/weapon chain and fires one Hitscan shot.
	bool FireSingleShot(float& OutFireInterval);

	// Starts the next delay task for automatic fire.
	void QueueNextShot(float FireInterval);

	// Applies immediate damage from the authoritative view trace; the muzzle is cosmetic.
	void FireHitscanShot(
		APawn* ShooterPawn,
		AShooterWeaponEquipmentActor* EquippedWeaponActor,
		UAbilitySystemComponent* SourceAbilitySystem,
		const FWeaponFireConfig& FireConfig,
		const FTransform& MuzzleTransform);

	// Sends the fire cue for muzzle flash, sound and local fire feedback.
	void ExecuteFireCue(
		APawn* ShooterPawn,
		AShooterWeaponEquipmentActor* EquippedWeaponActor,
		UAbilitySystemComponent* SourceAbilitySystem,
		const FVector& MuzzleLocation) const;

	// Continues automatic fire using the current weapon config.
	UFUNCTION()
	void HandleRepeatedFire();

	// Optional cost GE consumed once for every shot.
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Cost")
	TSubclassOf<UGameplayEffect> FireCostGameplayEffectClass;

	// Optional cooldown GE applied once for every shot.
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Cooldown")
	TSubclassOf<UGameplayEffect> FireCooldownGameplayEffectClass;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_WaitDelay> FireDelayTask;
};
