#pragma once

#include "UObject/Object.h"
#include "ShooterWeaponInstance.generated.h"

class UShooterInventoryComponent;
class UWeaponDataAsset;

UCLASS(Transient)
class SHOOTERGAME_API UShooterWeaponInstance : public UObject
{
	GENERATED_BODY()

public:
	int32 GetItemId() const { return ItemId; }
	UWeaponDataAsset* GetDefinition() const { return Definition; }
	uint32 GetMagazineRevision() const { return MagazineRevision; }
	int32 GetCurrentMagazineAmmo() const { return CurrentMagazineAmmo; }

	// Server game time. A release or reload does not reset this deadline.
	double GetNextAllowedFireTime() const { return NextAllowedFireTime; }
	double GetRemainingFireDelay(double Now) const { return FMath::Max(0.0, NextAllowedFireTime - Now); }

	virtual bool IsSupportedForNetworking() const override { return true; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	friend class UShooterInventoryComponent;

	void Initialize(int32 InItemId, UWeaponDataAsset& InDefinition);
	bool TryCommitShot(double Now);
	bool CanReload() const;
	bool ReloadMagazine();

	double NextAllowedFireTime = 0.0;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	int32 ItemId = INDEX_NONE;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	TObjectPtr<UWeaponDataAsset> Definition;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	int32 CurrentMagazineAmmo = 0;

	// Orders reliable shot snapshots against later replicated reloads.
	UPROPERTY(Replicated)
	uint32 MagazineRevision = 0;
};
