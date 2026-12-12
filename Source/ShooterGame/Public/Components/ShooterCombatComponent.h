#pragma once

#include "Components/ActorComponent.h"
#include "ShooterCombatComponent.generated.h"

class UAbilitySystemComponent;

USTRUCT()
struct FShooterReloadState
{
	GENERATED_BODY()

	UPROPERTY()
	float StartServerTime = -1.f;

	UPROPERTY()
	float DurationSeconds = 0.f;

	UPROPERTY()
	uint32 Sequence = 0;

	bool IsActive() const { return StartServerTime >= 0.f && DurationSeconds > 0.f; }
};

DECLARE_MULTICAST_DELEGATE(FOnShooterReloadStateChanged);

UCLASS(ClassGroup = (ShooterGame), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class SHOOTERGAME_API UShooterCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShooterCombatComponent();

	// Replicates combat stance state used by remote animation and gameplay.
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Shooter|Combat")
	bool IsAiming() const;

	UFUNCTION(BlueprintPure, Category = "Shooter|Combat")
	bool IsWeaponInteractionBlocked() const;

	bool IsFiring() const;
	void HandleOwnerDeath();
	void HandleOwnerRespawn();
	void HandleMatchEnded();
	void UninitializeForPawn();

	// Reload GA owns the execution. This component only publishes its presentation timeline.
	void PublishReload(float Duration, uint32& OutSequence);
	void ClearReload(uint32 Sequence);
	bool IsReloading() const { return ReloadState.IsActive(); }
	const FShooterReloadState& GetReloadState() const { return ReloadState; }
	FOnShooterReloadStateChanged OnReloadStateChanged;

private:
	UAbilitySystemComponent* GetOwningAbilitySystemComponent() const;

	UFUNCTION()
	void OnRep_ReloadState();

	UPROPERTY(ReplicatedUsing = OnRep_ReloadState)
	FShooterReloadState ReloadState;

	uint32 ReloadGeneration = 0;
	bool bOwnerDeathHandled = false;
};
