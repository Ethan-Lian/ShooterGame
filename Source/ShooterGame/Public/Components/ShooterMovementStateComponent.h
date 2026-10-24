#pragma once

#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "GameplayEffectTypes.h"
#include "ShooterMovementStateComponent.generated.h"

class UAbilitySystemComponent;
class ACharacter;

UCLASS(ClassGroup = (ShooterGame), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class SHOOTERGAME_API UShooterMovementStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShooterMovementStateComponent();

	// Caches movement input so sprint can enforce its forward-facing cone.
	void HandleMoveInput(const FVector2D& InputValue);

	// Records sprint input and tries to activate the sprint ability when movement direction allows it.
	bool StartSprintInput();

	// Clears sprint input and cancels any active sprint ability.
	bool StopSprintInput();

	// Cancels movement ability state during owner death handling.
	void HandleOwnerDeath();

	// Authority only, after the pad validates the current Pawn and match.
	void LaunchFromJumpPad(const FVector& LaunchVelocity, float FlightAirControl);

	// Binds movement attributes from the PlayerState-hosted ASC to this avatar's movement component.
	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);

	// Removes movement attribute bindings when the owning Pawn is unpossessed or destroyed.
	void UninitializeFromAbilitySystem();

	// Returns whether this component currently has an ASC binding.
	bool IsInitializedWithAbilitySystem() const { return AbilitySystemComponent != nullptr; }

	// Allows forward movement and diagonals up to 45 degrees to either side.
	UFUNCTION(BlueprintPure, Category = "Shooter|Movement")
	bool IsSprintDirectionAllowed() const;

	// Returns whether the ASC currently owns the sprinting state tag.
	UFUNCTION(BlueprintPure, Category = "Shooter|Movement")
	bool IsSprinting() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyJumpPadLaunch(const FVector& LaunchVelocity, float FlightAirControl);
	void RestoreJumpPadAirControl();

	UFUNCTION(Client, Reliable)
	void ClientLaunchFromJumpPad(FVector LaunchVelocity, float FlightAirControl);

	UFUNCTION()
	void HandleMovementModeChanged(ACharacter* Character, EMovementMode PreviousMovementMode, uint8 PreviousCustomMode);

	// Returns whether this component is running on the authoritative owner actor.
	bool IsOwnerAuthority() const;

	// Applies the latest movement speed attribute to CharacterMovement.
	void ApplyMaxWalkSpeed(float NewMaxWalkSpeed) const;

	// Reacts when GAS changes the authoritative movement speed attribute.
	void HandleMaxWalkSpeedChanged(const FOnAttributeChangeData& ChangeData);

	// Tries to match the active sprint ability to current input and direction state.
	bool RefreshSprintAbilityState();

	// Activates the sprint ability by GameplayTag.
	bool ActivateSprintAbility() const;

	// Cancels the sprint ability by GameplayTag.
	bool CancelSprintAbility() const;

	// Sends sprint press/release state to the server-authoritative sprint path.
	UFUNCTION(Server, Reliable)
	void ServerSetSprintInputPressed(bool bNewSprintInputPressed, FVector2D MoveInput);

	// Keeps the server-side sprint cone matched to the owning client's move input.
	UFUNCTION(Server, Reliable)
	void ServerUpdateSprintMoveInput(FVector2D MoveInput);

	UPROPERTY(Transient)
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	FDelegateHandle MaxWalkSpeedChangedDelegateHandle;

	FVector2D LastMoveInput = FVector2D::ZeroVector;

	bool bSprintInputPressed = false;

	float DefaultMaxWalkSpeed = 600.f;
	bool bDefaultMaxWalkSpeedCaptured = false;

	float SavedJumpPadAirControl = 0.f;
	bool bJumpPadAirControlActive = false;
};
