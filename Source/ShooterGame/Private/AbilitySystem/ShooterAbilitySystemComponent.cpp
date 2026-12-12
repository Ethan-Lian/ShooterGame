#include "AbilitySystem/ShooterAbilitySystemComponent.h"

#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "AbilitySystem/ShooterGameplayTags.h"

void UShooterAbilitySystemComponent::AbilityInputTagPressed(FGameplayTag InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	ABILITYLIST_SCOPE_LOCK();
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (!Spec.GetDynamicSpecSourceTags().HasTag(InputTag) || Spec.Ability == nullptr)
		{
			continue;
		}

		Spec.InputPressed = true;
		if (Spec.IsActive())
		{
			AbilitySpecInputPressed(Spec);
			continue;
		}

		TryActivateAbility(Spec.Handle);
	}
}

void UShooterAbilitySystemComponent::AbilityInputTagReleased(FGameplayTag InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	ABILITYLIST_SCOPE_LOCK();
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (!Spec.GetDynamicSpecSourceTags().HasTag(InputTag))
		{
			continue;
		}

		Spec.InputPressed = false;
		if (Spec.IsActive())
		{
			UGameplayAbility* Instance = Spec.GetPrimaryInstance();
			const FPredictionKey Key = Instance ? Instance->GetCurrentActivationInfo().GetActivationPredictionKey() : FPredictionKey();
			AbilitySpecInputReleased(Spec);
			if (InputTag == TAG_Input_Sprint)
			{
				CancelAbilityHandle(Spec.Handle);
			}
			else if (Instance && (InputTag == TAG_Input_Fire || InputTag == TAG_Input_Aim))
			{
				InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputReleased, Spec.Handle, Key);
			}
		}
	}
}

void UShooterAbilitySystemComponent::ClearAbilityInput()
{
	ABILITYLIST_SCOPE_LOCK();
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		Spec.InputPressed = false;
	}
}

void UShooterAbilitySystemComponent::RequestWeaponSlot(int32 Slot)
{
	ABILITYLIST_SCOPE_LOCK();
	for (const FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (Spec.Ability && Spec.Ability->IsA<UGA_SwitchWeapon>() && Spec.SourceObject.Get() == GetAvatarActor()
			&& GetAvatarActor() && !Spec.PendingRemove)
		{
			FGameplayEventData Event;
			Event.EventTag = TAG_Ability_Weapon_Switch;
			Event.EventMagnitude = static_cast<float>(Slot);
			ServerTryActivateAbilityWithEventData(Spec.Handle, false, FPredictionKey(), Event);
			return;
		}
	}
}

void UShooterAbilitySystemComponent::ServerSubmitShot_Implementation(const FShooterShotRequest& Request)
{
	FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Request.SpecHandle, EConsiderPending::None);
	UGA_FireWeapon* Fire = Spec ? Cast<UGA_FireWeapon>(Spec->GetPrimaryInstance()) : nullptr;
	const UShooterWeaponInstance* Weapon = Spec ? Cast<UShooterWeaponInstance>(Spec->SourceObject.Get()) : nullptr;
	FShooterShotSnapshot Snapshot;
	if (Fire && Weapon && Weapon->GetItemId() == Request.ItemId)
	{
		Snapshot = Fire->ProcessShotRequest(Request, *Weapon);
	}
	// Revoked grants have no live ledger to update. Never route their reply to a replacement.
	ClientResolveShot(Request, Snapshot);
}

void UShooterAbilitySystemComponent::ClientResolveShot_Implementation(
	const FShooterShotRequest& Request, const FShooterShotSnapshot& Snapshot)
{
	FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Request.SpecHandle, EConsiderPending::None);
	UGA_FireWeapon* Fire = Spec ? Cast<UGA_FireWeapon>(Spec->GetPrimaryInstance()) : nullptr;
	const UShooterWeaponInstance* Weapon = Spec ? Cast<UShooterWeaponInstance>(Spec->SourceObject.Get()) : nullptr;
	if (Fire && Weapon && Weapon->GetItemId() == Request.ItemId)
	{
		Fire->ReceiveShotSnapshot(Request, Snapshot);
	}
}
