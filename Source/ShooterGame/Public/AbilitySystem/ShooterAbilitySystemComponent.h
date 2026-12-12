#pragma once

#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterShot.h"
#include "ShooterAbilitySystemComponent.generated.h"

UCLASS()
class SHOOTERGAME_API UShooterAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	void AbilityInputTagPressed(FGameplayTag InputTag);
	void AbilityInputTagReleased(FGameplayTag InputTag);
	void ClearAbilityInput();
	void RequestWeaponSlot(int32 Slot);

	// Same actor channel as GAS activation and release, including a tap within one frame.
	UFUNCTION(Server, Reliable)
	void ServerSubmitShot(const FShooterShotRequest& Request);

private:
	UFUNCTION(Client, Reliable)
	void ClientResolveShot(const FShooterShotRequest& Request, const FShooterShotSnapshot& Snapshot);
};
