#include "Components/ShooterMovementStateComponent.h"

#include "AbilitySystem/Attributes/MovementAttributeSet.h"
#include "AbilitySystem/ShooterAbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/ShooterCombatComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameState/ShooterGameState.h"
#include "Interfaces/ShooterCombatInterface.h"
#include "Engine/World.h"

UShooterMovementStateComponent::UShooterMovementStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UShooterMovementStateComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->MovementModeChangedDelegate.AddUniqueDynamic(this, &ThisClass::HandleMovementModeChanged);
	}
}

void UShooterMovementStateComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->MovementModeChangedDelegate.RemoveDynamic(this, &ThisClass::HandleMovementModeChanged);
	}
	RestoreJumpPadAirControl();
	Super::EndPlay(EndPlayReason);
}

void UShooterMovementStateComponent::LaunchFromJumpPad(const FVector& LaunchVelocity, float FlightAirControl)
{
	check(IsOwnerAuthority());
	const ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	if (!Character->IsLocallyControlled())
	{
		// LaunchCharacter is local movement state, not an RPC. The autonomous Pawn needs the same launch.
		ClientLaunchFromJumpPad(LaunchVelocity, FlightAirControl);
	}
	ApplyJumpPadLaunch(LaunchVelocity, FlightAirControl);
}

void UShooterMovementStateComponent::ClientLaunchFromJumpPad_Implementation(FVector LaunchVelocity, float FlightAirControl)
{
	const ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	// A delayed confirmation belongs to this Pawn, never to its replacement after respawn.
	if (!Character->IsLocallyControlled() || AbilitySystemComponent == nullptr
		|| AbilitySystemComponent->GetAvatarActor() != Character
		|| AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead)
		|| State == nullptr || !State->IsMatchGameplayAllowed()
		|| Character->GetCharacterMovement()->MovementMode == MOVE_None)
	{
		return;
	}
	ApplyJumpPadLaunch(LaunchVelocity, FlightAirControl);
}

void UShooterMovementStateComponent::ApplyJumpPadLaunch(const FVector& LaunchVelocity, float FlightAirControl)
{
	ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!bJumpPadAirControlActive)
	{
		SavedJumpPadAirControl = Movement->AirControl;
		bJumpPadAirControlActive = true;
	}
	Movement->AirControl = FMath::Clamp(FlightAirControl, 0.f, 1.f);
	Character->LaunchCharacter(LaunchVelocity, true, true);
}

void UShooterMovementStateComponent::RestoreJumpPadAirControl()
{
	if (bJumpPadAirControlActive)
	{
		bJumpPadAirControlActive = false;
		CastChecked<ACharacter>(GetOwner())->GetCharacterMovement()->AirControl = SavedJumpPadAirControl;
	}
}

void UShooterMovementStateComponent::HandleMovementModeChanged(ACharacter* Character,
	EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	if (!Character->GetCharacterMovement()->IsFalling())
	{
		RestoreJumpPadAirControl();
	}
}

void UShooterMovementStateComponent::HandleMoveInput(const FVector2D& InputValue)
{
	const bool bWasSprintDirectionAllowed = IsSprintDirectionAllowed();
	LastMoveInput = InputValue;

	if (bSprintInputPressed)
	{
		RefreshSprintAbilityState();

		// The server only uses this input to evaluate the sprint cone. Repeated
		// values and direction changes within the same cone need no extra RPC.
		if (bSprintInputPressed && !IsOwnerAuthority()
			&& bWasSprintDirectionAllowed != IsSprintDirectionAllowed())
		{
			ServerUpdateSprintMoveInput(LastMoveInput);
		}
	}
}

bool UShooterMovementStateComponent::StartSprintInput()
{
	if (bSprintInputPressed)
	{
		return false;
	}

	bSprintInputPressed = true;
	const bool bSprintStateChanged = RefreshSprintAbilityState();

	if (!IsOwnerAuthority())
	{
		ServerSetSprintInputPressed(true, LastMoveInput);
	}

	return bSprintStateChanged;
}

bool UShooterMovementStateComponent::StopSprintInput()
{
	if (!bSprintInputPressed)
	{
		return false;
	}

	bSprintInputPressed = false;
	const bool bSprintStateChanged = CancelSprintAbility();

	if (!IsOwnerAuthority())
	{
		ServerSetSprintInputPressed(false, LastMoveInput);
	}

	return bSprintStateChanged;
}

void UShooterMovementStateComponent::HandleOwnerDeath()
{
	RestoreJumpPadAirControl();
	bSprintInputPressed = false;
	LastMoveInput = FVector2D::ZeroVector;
	CancelSprintAbility();
}

void UShooterMovementStateComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent == InAbilitySystemComponent)
	{
		return;
	}

	if (AbilitySystemComponent != nullptr && MaxWalkSpeedChangedDelegateHandle.IsValid())
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UMovementAttributeSet::GetMaxWalkSpeedAttribute()).Remove(MaxWalkSpeedChangedDelegateHandle);
		MaxWalkSpeedChangedDelegateHandle.Reset();
	}

	AbilitySystemComponent = InAbilitySystemComponent;
	if (AbilitySystemComponent == nullptr)
	{
		return;
	}

	if (!bDefaultMaxWalkSpeedCaptured)
	{
		if (const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
		{
			if (const UCharacterMovementComponent* CharacterMovement = OwnerCharacter->GetCharacterMovement())
			{
				DefaultMaxWalkSpeed = CharacterMovement->MaxWalkSpeed;
				bDefaultMaxWalkSpeedCaptured = true;
			}
		}
	}

	MaxWalkSpeedChangedDelegateHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UMovementAttributeSet::GetMaxWalkSpeedAttribute()).AddUObject(
			this,
			&UShooterMovementStateComponent::HandleMaxWalkSpeedChanged);

	ApplyMaxWalkSpeed(AbilitySystemComponent->GetNumericAttribute(UMovementAttributeSet::GetMaxWalkSpeedAttribute()));
}

void UShooterMovementStateComponent::UninitializeFromAbilitySystem()
{
	RestoreJumpPadAirControl();

	if (UAbilitySystemComponent* BoundAbilitySystemComponent = AbilitySystemComponent.Get())
	{
		if (BoundAbilitySystemComponent->GetAvatarActor() == GetOwner())
		{
			CancelSprintAbility();
		}

		if (MaxWalkSpeedChangedDelegateHandle.IsValid())
		{
			BoundAbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
				UMovementAttributeSet::GetMaxWalkSpeedAttribute()).Remove(MaxWalkSpeedChangedDelegateHandle);
		}
	}

	MaxWalkSpeedChangedDelegateHandle.Reset();
	AbilitySystemComponent = nullptr;
	bSprintInputPressed = false;
	LastMoveInput = FVector2D::ZeroVector;

	if (bDefaultMaxWalkSpeedCaptured)
	{
		ApplyMaxWalkSpeed(DefaultMaxWalkSpeed);
	}
}

bool UShooterMovementStateComponent::IsSprintDirectionAllowed() const
{
	constexpr float ForwardThreshold = 0.5f;

	// Include keyboard diagonals in the forward 90-degree sprint cone.
	return LastMoveInput.Y > ForwardThreshold && FMath::Abs(LastMoveInput.X) <= LastMoveInput.Y;
}

bool UShooterMovementStateComponent::IsSprinting() const
{
	return AbilitySystemComponent != nullptr
		&& AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Movement_Sprinting);
}

bool UShooterMovementStateComponent::IsOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor != nullptr && OwnerActor->HasAuthority();
}

void UShooterMovementStateComponent::ApplyMaxWalkSpeed(float NewMaxWalkSpeed) const
{
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* CharacterMovement = OwnerCharacter != nullptr
		? OwnerCharacter->GetCharacterMovement()
		: nullptr;
	if (CharacterMovement == nullptr)
	{
		return;
	}

	CharacterMovement->MaxWalkSpeed = FMath::Max(0.f, NewMaxWalkSpeed);
}

void UShooterMovementStateComponent::HandleMaxWalkSpeedChanged(const FOnAttributeChangeData& ChangeData)
{
	ApplyMaxWalkSpeed(ChangeData.NewValue);
}

bool UShooterMovementStateComponent::RefreshSprintAbilityState()
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner());
	const UShooterCombatComponent* Combat = CombatOwner != nullptr ? CombatOwner->GetShooterCombatComponent() : nullptr;
	if (Combat != nullptr && Combat->IsFireInputPressed())
	{
		// Require a fresh sprint press after firing, including delayed server input.
		bSprintInputPressed = false;
		return CancelSprintAbility();
	}

	const AShooterGameState* ShooterGameState = GetWorld()->GetGameState<AShooterGameState>();
	if (!bSprintInputPressed || !IsSprintDirectionAllowed()
		|| ShooterGameState == nullptr || !ShooterGameState->IsMatchGameplayAllowed())
	{
		return CancelSprintAbility();
	}

	if (IsSprinting())
	{
		return false;
	}

	return ActivateSprintAbility();
}

bool UShooterMovementStateComponent::ActivateSprintAbility() const
{
	UShooterAbilitySystemComponent* ShooterASC = Cast<UShooterAbilitySystemComponent>(AbilitySystemComponent.Get());
	if (ShooterASC == nullptr)
	{
		return false;
	}

	ShooterASC->AbilityInputTagPressed(TAG_Input_Sprint);
	return true;
}

bool UShooterMovementStateComponent::CancelSprintAbility() const
{
	UShooterAbilitySystemComponent* ShooterASC = Cast<UShooterAbilitySystemComponent>(AbilitySystemComponent.Get());
	if (ShooterASC == nullptr)
	{
		return false;
	}

	ShooterASC->AbilityInputTagReleased(TAG_Input_Sprint);
	return true;
}

void UShooterMovementStateComponent::ServerSetSprintInputPressed_Implementation(bool bNewSprintInputPressed, FVector2D MoveInput)
{
	bSprintInputPressed = bNewSprintInputPressed;
	LastMoveInput = MoveInput;

	if (bSprintInputPressed)
	{
		RefreshSprintAbilityState();
	}
	else
	{
		CancelSprintAbility();
	}
}

void UShooterMovementStateComponent::ServerUpdateSprintMoveInput_Implementation(FVector2D MoveInput)
{
	LastMoveInput = MoveInput;

	if (bSprintInputPressed)
	{
		RefreshSprintAbilityState();
	}
}
