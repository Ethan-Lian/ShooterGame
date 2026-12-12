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
	int32 GetCurrentMagazineAmmo() const { return CurrentMagazineAmmo; }

	virtual bool IsSupportedForNetworking() const override { return true; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	friend class UShooterInventoryComponent;

	void Initialize(int32 InItemId, UWeaponDataAsset& InDefinition);
	bool ConsumeMagazineRound();
	bool CanReload() const;
	bool ReloadMagazine();

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	int32 ItemId = INDEX_NONE;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	TObjectPtr<UWeaponDataAsset> Definition;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon")
	int32 CurrentMagazineAmmo = 0;
};
