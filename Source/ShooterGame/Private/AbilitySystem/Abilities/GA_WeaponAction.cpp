#include "AbilitySystem/Abilities/GA_WeaponAction.h"

#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Character/PlayerCharacter.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterInventoryComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"

UGA_WeaponAction::UGA_WeaponAction()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnlyTermination;
	ActivationBlockedTags.AddTag(TAG_State_Dead);
}

bool UGA_WeaponAction::IsCurrentWeapon(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const
{
	const APlayerCharacter* Pawn = Cast<APlayerCharacter>(ActorInfo->AvatarActor.Get());
	const UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	return Pawn && ASC && !Pawn->IsActorBeingDestroyed() && !Pawn->GetCombatComponent()->IsWeaponInteractionBlocked()
		&& Pawn->GetWeaponEquipmentComponent()->IsCurrentWeaponSpec(*ASC, Handle);
}

bool UGA_WeaponAction::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags)
		&& IsCurrentWeapon(Handle, ActorInfo)
		&& !CastChecked<APlayerCharacter>(ActorInfo->AvatarActor.Get())->GetCombatComponent()->IsReloading();
}

void UGA_WeaponAction::WaitForRelease()
{
	UAbilityTask_WaitInputRelease* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);
	Release->OnRelease.AddDynamic(this, &UGA_WeaponAction::OnReleased);
	Release->ReadyForActivation();
}

void UGA_WeaponAction::OnReleased(float HeldSeconds)
{
	// WaitInputRelease sends the keyed event. Both peers finish their own activation.
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

UGA_Aim::UGA_Aim()
{
	SetAssetTags(FGameplayTagContainer(TAG_Ability_Weapon_Aim));
	ActivationOwnedTags.AddTag(TAG_State_Weapon_Aiming);
	CancelAbilitiesWithTag.AddTag(TAG_Ability_Movement_Sprint);
}

void UGA_Aim::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const bool bCommitted = CommitAbility(Handle, ActorInfo, ActivationInfo);
	if (!IsActive() || CurrentActivationInfo.GetActivationPredictionKey() != ActivationInfo.GetActivationPredictionKey())
	{
		return;
	}
	if (!bCommitted || !IsCurrentWeapon(Handle, ActorInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	WaitForRelease();
}

UGA_Reload::UGA_Reload()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TAG_Ability_Weapon_Reload));
	CancelAbilitiesWithTag.AddTag(TAG_Ability_Weapon_Fire);
	CancelAbilitiesWithTag.AddTag(TAG_Ability_Weapon_Aim);
	BlockAbilitiesWithTag.AddTag(TAG_Ability_Weapon_Fire);
	BlockAbilitiesWithTag.AddTag(TAG_Ability_Weapon_Aim);
}

bool UGA_Reload::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// A tap can arrive immediately after Fire, before ammo replication reaches the owner.
	const APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(ActorInfo->AvatarActor.Get());
	const UShooterWeaponInstance* Weapon = Pawn->GetWeaponEquipmentComponent()->GetEquippedWeaponInstance();
	const float Duration = Weapon->GetDefinition()->AmmoConfig.ReloadDurationSeconds;
	return FMath::IsFinite(Duration) && Duration > 0.f
		&& (!Pawn->HasAuthority() || Pawn->GetInventoryComponent()->CanReload(Weapon->GetItemId()));
}

void UGA_Reload::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const bool bCommitted = IsCurrentWeapon(Handle, ActorInfo) && CommitAbility(Handle, ActorInfo, ActivationInfo);
	if (!IsActive() || CurrentActivationInfo.GetActivationPredictionKey() != ActivationInfo.GetActivationPredictionKey())
	{
		return;
	}
	if (!bCommitted || !IsCurrentWeapon(Handle, ActorInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(ActorInfo->AvatarActor.Get());
	const UShooterWeaponInstance* Weapon = Pawn->GetWeaponEquipmentComponent()->GetEquippedWeaponInstance();
	const float Duration = Weapon->GetDefinition()->AmmoConfig.ReloadDurationSeconds;
	ReloadOwner = Pawn->GetCombatComponent();
	ReloadOwner->PublishReload(Duration, ReloadSequence);
	if (IsActive() && CurrentActivationInfo.GetActivationPredictionKey() == ActivationInfo.GetActivationPredictionKey()
		&& ReloadOwner.IsValid() && ReloadOwner->GetReloadState().Sequence == ReloadSequence)
	{
		UAbilityTask_WaitDelay* Delay = UAbilityTask_WaitDelay::WaitDelay(this, Duration);
		Delay->OnFinish.AddDynamic(this, &UGA_Reload::FinishReload);
		Delay->ReadyForActivation();
	}
}

void UGA_Reload::FinishReload()
{
	if (IsActive() && ReloadOwner.IsValid() && ReloadOwner->GetReloadState().Sequence == ReloadSequence
		&& IsCurrentWeapon(CurrentSpecHandle, CurrentActorInfo))
	{
		APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(GetAvatarActorFromActorInfo());
		Pawn->GetInventoryComponent()->ReloadMagazine(Pawn->GetWeaponEquipmentComponent()->GetEquippedItemId());
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UGA_Reload::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	UShooterCombatComponent* Combat = ReloadOwner.Get();
	ReloadOwner.Reset();
	if (Combat)
	{
		Combat->ClearReload(ReloadSequence);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

UGA_SwitchWeapon::UGA_SwitchWeapon()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnlyTermination;
	SetAssetTags(FGameplayTagContainer(TAG_Ability_Weapon_Switch));
	ActivationBlockedTags.AddTag(TAG_State_Dead);
}

void UGA_SwitchWeapon::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(ActorInfo->AvatarActor.Get());
	if (Pawn && Pawn == GetCurrentSourceObject() && TriggerEventData &&
		(TriggerEventData->EventMagnitude == 0.f || TriggerEventData->EventMagnitude == 1.f))
	{
		Pawn->GetWeaponEquipmentComponent()->SwitchToSlot(static_cast<int32>(TriggerEventData->EventMagnitude), Handle);
	}
	if (IsActive() && CurrentActivationInfo.GetActivationPredictionKey() == ActivationInfo.GetActivationPredictionKey())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
	}
}
