#include "Weapon/ShooterWeaponInstance.h"

#include "Net/UnrealNetwork.h"
#include "Weapon/WeaponDataAsset.h"

void UShooterWeaponInstance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShooterWeaponInstance, ItemId);
	DOREPLIFETIME(UShooterWeaponInstance, Definition);
	DOREPLIFETIME(UShooterWeaponInstance, CurrentMagazineAmmo);
	DOREPLIFETIME(UShooterWeaponInstance, MagazineRevision);
}

void UShooterWeaponInstance::Initialize(int32 InItemId, UWeaponDataAsset& InDefinition)
{
	ItemId = InItemId;
	Definition = &InDefinition;
	CurrentMagazineAmmo = InDefinition.AmmoConfig.MagazineSize;
}

bool UShooterWeaponInstance::TryCommitShot(double Now)
{
	if (CurrentMagazineAmmo <= 0 || Now < NextAllowedFireTime)
	{
		return false;
	}

	--CurrentMagazineAmmo;
	++MagazineRevision;
	NextAllowedFireTime = Now + Definition->FireConfig.FireInterval;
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
	++MagazineRevision;
	return true;
}
