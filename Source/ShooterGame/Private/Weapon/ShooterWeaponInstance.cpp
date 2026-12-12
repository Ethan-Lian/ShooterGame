#include "Weapon/ShooterWeaponInstance.h"

#include "Net/UnrealNetwork.h"
#include "Weapon/WeaponDataAsset.h"

void UShooterWeaponInstance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShooterWeaponInstance, ItemId);
	DOREPLIFETIME(UShooterWeaponInstance, Definition);
	DOREPLIFETIME(UShooterWeaponInstance, CurrentMagazineAmmo);
}

void UShooterWeaponInstance::Initialize(int32 InItemId, UWeaponDataAsset& InDefinition)
{
	ItemId = InItemId;
	Definition = &InDefinition;
	CurrentMagazineAmmo = InDefinition.AmmoConfig.MagazineSize;
}

bool UShooterWeaponInstance::ConsumeMagazineRound()
{
	if (CurrentMagazineAmmo <= 0)
	{
		return false;
	}

	--CurrentMagazineAmmo;
	return true;
}

bool UShooterWeaponInstance::CanReload() const
{
	return Definition != nullptr && CurrentMagazineAmmo < Definition->AmmoConfig.MagazineSize;
}

bool UShooterWeaponInstance::ReloadMagazine()
{
	if (!CanReload())
	{
		return false;
	}

	CurrentMagazineAmmo = Definition->AmmoConfig.MagazineSize;
	return true;
}
