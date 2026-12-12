#include "Components/ShooterInventoryComponent.h"

#include "Net/UnrealNetwork.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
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

const UShooterWeaponInstance* UShooterInventoryComponent::GetDefaultWeaponInstance() const
{
	return WeaponInstances.IsEmpty() ? nullptr : WeaponInstances[0].Get();
}

bool UShooterInventoryComponent::AddWeaponFromDefinition(UWeaponDataAsset* WeaponDefinition, int32& OutItemId)
{
	OutItemId = INDEX_NONE;
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || WeaponDefinition == nullptr
		|| WeaponDefinition->EquipmentActorClass == nullptr || !WeaponInstances.IsEmpty())
	{
		return false;
	}

	UShooterWeaponInstance* Weapon = NewObject<UShooterWeaponInstance>(this);
	Weapon->Initialize(NextItemId++, *WeaponDefinition);
	WeaponInstances.Add(Weapon);
	AddReplicatedSubObject(Weapon, COND_OwnerOnly);
	OutItemId = Weapon->GetItemId();
	return true;
}

bool UShooterInventoryComponent::RemoveWeaponByItemId(int32 ItemId)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return false;
	}

	const int32 Index = FindWeaponIndexByItemId(ItemId);
	if (Index == INDEX_NONE)
	{
		return false;
	}

	RemoveReplicatedSubObject(WeaponInstances[Index].Get());
	WeaponInstances.RemoveAt(Index);
	return true;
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

bool UShooterInventoryComponent::ConsumeMagazineRound(int32 ItemId)
{
	const int32 Index = FindWeaponIndexByItemId(ItemId);
	if (!GetOwner()->HasAuthority() || Index == INDEX_NONE || !WeaponInstances[Index]->ConsumeMagazineRound())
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
