#include "Components/ShooterCombatComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Interfaces/ShooterCombatInterface.h"
#include "Net/UnrealNetwork.h"
#include "GameState/ShooterGameState.h"
#include "Engine/World.h"

UShooterCombatComponent::UShooterCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UShooterCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShooterCombatComponent, ReloadState);
}

bool UShooterCombatComponent::IsAiming() const
{
	const UAbilitySystemComponent* ASC = GetOwningAbilitySystemComponent();
	return ASC && ASC->GetAvatarActor() == GetOwner() && ASC->HasMatchingGameplayTag(TAG_State_Weapon_Aiming);
}

bool UShooterCombatComponent::IsFiring() const
{
	const UAbilitySystemComponent* ASC = GetOwningAbilitySystemComponent();
	return ASC && ASC->GetAvatarActor() == GetOwner() && ASC->HasMatchingGameplayTag(TAG_State_Weapon_Firing);
}

void UShooterCombatComponent::HandleOwnerDeath()
{
	bOwnerDeathHandled = true;
	ClearReload(ReloadState.Sequence);
}

void UShooterCombatComponent::HandleOwnerRespawn()
{
	bOwnerDeathHandled = false;
}

void UShooterCombatComponent::HandleMatchEnded()
{
	UAbilitySystemComponent* ASC = GetOwningAbilitySystemComponent();
	if (ASC && ASC->GetAvatarActor() == GetOwner())
	{
		FGameplayTagContainer Actions;
		Actions.AddTag(TAG_Ability_Weapon_Fire);
		Actions.AddTag(TAG_Ability_Weapon_Aim);
		Actions.AddTag(TAG_Ability_Weapon_Reload);
		ASC->CancelAbilities(&Actions);
	}
	ClearReload(ReloadState.Sequence);
}

void UShooterCombatComponent::UninitializeForPawn()
{
	ClearReload(ReloadState.Sequence);
	bOwnerDeathHandled = false;
}

UAbilitySystemComponent* UShooterCombatComponent::GetOwningAbilitySystemComponent() const
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner());
	return CombatOwner != nullptr ? CombatOwner->GetShooterAbilitySystemComponent() : nullptr;
}

bool UShooterCombatComponent::IsWeaponInteractionBlocked() const
{
	if (bOwnerDeathHandled)
	{
		return true;
	}

	const UAbilitySystemComponent* AbilitySystemComponent = GetOwningAbilitySystemComponent();
	const AShooterGameState* ShooterGameState = GetWorld()->GetGameState<AShooterGameState>();
	return (AbilitySystemComponent != nullptr && AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead))
		|| ShooterGameState == nullptr || !ShooterGameState->IsMatchGameplayAllowed();
}

void UShooterCombatComponent::PublishReload(float Duration, uint32& OutSequence)
{
	check(GetOwner()->HasAuthority());
	OutSequence = ++ReloadGeneration;
	ReloadState.StartServerTime = GetWorld()->GetTimeSeconds();
	ReloadState.DurationSeconds = Duration;
	ReloadState.Sequence = OutSequence;
	GetOwner()->ForceNetUpdate();
	OnRep_ReloadState();
}

void UShooterCombatComponent::ClearReload(uint32 Sequence)
{
	if (GetOwner()->HasAuthority() && ReloadState.IsActive() && ReloadState.Sequence == Sequence)
	{
		ReloadState = {};
		GetOwner()->ForceNetUpdate();
		OnRep_ReloadState();
	}
}

void UShooterCombatComponent::OnRep_ReloadState()
{
	OnReloadStateChanged.Broadcast();
}
