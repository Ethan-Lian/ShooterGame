#pragma once

#include "Components/ActorComponent.h"
#include "ShooterFirstPersonPresentationComponent.generated.h"

class APlayerCharacter;
class UShooterCombatComponent;
class USkeletalMeshComponent;

UCLASS(ClassGroup = (ShooterGame), BlueprintType, meta = (BlueprintSpawnableComponent))
class SHOOTERGAME_API UShooterFirstPersonPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShooterFirstPersonPresentationComponent();

	void InitializePresentation();
	void RefreshPresentation();
	void SetLookInput(const FVector2D& InputValue);
	void PlayConfirmedFire();
	void StopReloadPresentation();

	USkeletalMeshComponent* GetFirstPersonWeapon() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void BindCombatComponent();
	void HandleReloadStateChanged();
	bool CanPresentReload(const APlayerCharacter* Pawn) const;
	void RefreshReloadPresentation();

	TWeakObjectPtr<UShooterCombatComponent> BoundCombatComponent;
	FDelegateHandle ReloadStateChangedDelegateHandle;
	FVector ViewMeshLocation = FVector::ZeroVector;
	FVector2D LookSway = FVector2D::ZeroVector;
	float WeaponRecoil = 0.f;
	float CameraRecoil = 0.f;
	float AimBlend = 0.f;
	uint32 PresentedReloadSequence = 0;
	bool bReloadPresentationActive = false;
	bool bPresentationInitialized = false;
};
