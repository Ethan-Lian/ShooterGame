#include "Components/ShooterInventoryComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"

UShooterInventoryComponent::UShooterInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
}

void UShooterInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UShooterInventoryComponent, WeaponInstances, COND_OwnerOnly);
}

const UShooterWeaponInstance* UShooterInventoryComponent::FindWeaponByItemId(int32 ItemId) const
{
	const int32 Index = FindWeaponIndexByItemId(ItemId);
	return Index != INDEX_NONE ? WeaponInstances[Index].Get() : nullptr;
}

UShooterWeaponInstance* UShooterInventoryComponent::InitializeLoadout(
	APawn& Pawn, UWeaponDataAsset& Primary, UWeaponDataAsset& Secondary)
{
	if (!GetOwner()->HasAuthority() || Pawn.GetPlayerState() != GetOwner())
	{
		return nullptr;
	}

	if (LoadoutPawn != FObjectKey(&Pawn))
	{
		ResetLoadout();
		LoadoutPawn = FObjectKey(&Pawn);
		AddWeapon(Primary);
		AddWeapon(Secondary);
		GetOwner()->ForceNetUpdate();
	}
	return WeaponInstances[0];
}

UShooterWeaponInstance* UShooterInventoryComponent::GetSlotForPawn(const APawn& Pawn, int32 Slot) const
{
	return LoadoutPawn == FObjectKey(&Pawn) && WeaponInstances.IsValidIndex(Slot) ? WeaponInstances[Slot].Get() : nullptr;
}

void UShooterInventoryComponent::AddWeapon(UWeaponDataAsset& Definition)
{
	UShooterWeaponInstance* Weapon = NewObject<UShooterWeaponInstance>(this);
	Weapon->Initialize(NextItemId++, Definition);
	WeaponInstances.Add(Weapon);
	AddReplicatedSubObject(Weapon, COND_OwnerOnly);
}

void UShooterInventoryComponent::ClearLoadoutForPawn(const APawn& Pawn)
{
	if (GetOwner()->HasAuthority() && LoadoutPawn == FObjectKey(&Pawn))
	{
		ResetLoadout();
		GetOwner()->ForceNetUpdate();
	}
}

void UShooterInventoryComponent::ResetLoadout()
{
	for (UShooterWeaponInstance* Weapon : WeaponInstances)
	{
		RemoveReplicatedSubObject(Weapon);
	}
	WeaponInstances.Reset();
	LoadoutPawn = FObjectKey();
}

int32 UShooterInventoryComponent::FindWeaponIndexByItemId(int32 ItemId) const
{
	if (ItemId == INDEX_NONE)
	{
		return INDEX_NONE;
	}

	return WeaponInstances.IndexOfByPredicate([ItemId](const TObjectPtr<UShooterWeaponInstance>& Weapon)
	{
		return Weapon != nullptr && Weapon->GetItemId() == ItemId;
	});
}

bool UShooterInventoryComponent::TryCommitShot(UShooterWeaponInstance& Weapon)
{
	if (!GetOwner()->HasAuthority() || !WeaponInstances.Contains(&Weapon)
		|| !Weapon.TryCommitShot(GetWorld()->GetTimeSeconds()))
	{
		return false;
	}
	GetOwner()->ForceNetUpdate();
	return true;
}

bool UShooterInventoryComponent::CanReload(int32 ItemId) const
{
	const UShooterWeaponInstance* Weapon = FindWeaponByItemId(ItemId);
	return Weapon != nullptr && Weapon->CanReload();
}

bool UShooterInventoryComponent::ReloadMagazine(int32 ItemId)
{
	const int32 Index = FindWeaponIndexByItemId(ItemId);
	if (!GetOwner()->HasAuthority() || Index == INDEX_NONE || !WeaponInstances[Index]->ReloadMagazine())
	{
		return false;
	}
	GetOwner()->ForceNetUpdate();
	return true;
}
