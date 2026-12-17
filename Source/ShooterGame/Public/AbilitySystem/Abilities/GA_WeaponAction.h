#pragma once

#include "Abilities/GameplayAbility.h"
#include "GA_WeaponAction.generated.h"

class UShooterCombatComponent;

UCLASS(Abstract)
class SHOOTERGAME_API UGA_WeaponAction : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_WeaponAction();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;

protected:
	bool IsCurrentWeapon(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const;
	void WaitForRelease();

private:
	UFUNCTION()
	void OnReleased(float HeldSeconds);
};

UCLASS()
class SHOOTERGAME_API UGA_Aim : public UGA_WeaponAction
{
	GENERATED_BODY()

public:
	UGA_Aim();
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

UCLASS()
class SHOOTERGAME_API UGA_Reload : public UGA_WeaponAction
{
	GENERATED_BODY()

public:
	UGA_Reload();
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	UFUNCTION()
	void FinishReload();

	TWeakObjectPtr<UShooterCombatComponent> ReloadOwner;
	uint32 ReloadSequence = 0;
};

UCLASS()
class SHOOTERGAME_API UGA_SwitchWeapon : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_SwitchWeapon();
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
