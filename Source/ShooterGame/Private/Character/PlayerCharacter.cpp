#include "Character/PlayerCharacter.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "AbilitySystem/Attributes/CombatAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "Components/ShooterHealthComponent.h"
#include "Components/ShooterInventoryComponent.h"
#include "Components/ShooterMovementStateComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HUD/ShooterHUD.h"
#include "PlayerState/ShooterPlayerState.h"
#include "ShooterGame.h"
#include "Settings/ShooterLocalSettings.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/ConstructorHelpers.h"

APlayerCharacter::APlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Let the controller drive the camera while movement controls the actor facing.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(60.f);
	CrouchedEyeHeight = 48.f;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetRootComponent());
	CameraBoom->TargetArmLength = 400.f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	FirstPersonArms = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArms"));
	FirstPersonArms->SetupAttachment(FollowCamera);
	FirstPersonArms->SetOnlyOwnerSee(true);
	FirstPersonArms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArms->SetCastShadow(false);
	FirstPersonArms->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	FirstPersonArms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	FirstPersonWeapon = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonWeapon"));
	FirstPersonWeapon->SetupAttachment(FirstPersonArms, TEXT("ik_hand_gun"));
	FirstPersonWeapon->SetOnlyOwnerSee(true);
	FirstPersonWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonWeapon->SetCastShadow(false);
	FirstPersonWeapon->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);

	FirstPersonMagazine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonMagazine"));
	FirstPersonMagazine->SetupAttachment(FirstPersonWeapon, TEXT("Magazine"));
	FirstPersonMagazine->SetOnlyOwnerSee(true);
	FirstPersonMagazine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonMagazine->SetCastShadow(false);
	FirstPersonMagazine->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);

	HealthComponent = CreateDefaultSubobject<UShooterHealthComponent>(TEXT("HealthComponent"));
	CombatComponent = CreateDefaultSubobject<UShooterCombatComponent>(TEXT("CombatComponent"));
	MovementStateComponent = CreateDefaultSubobject<UShooterMovementStateComponent>(TEXT("MovementStateComponent"));
	WeaponEquipmentComponent = CreateDefaultSubobject<UShooterWeaponEquipmentComponent>(TEXT("WeaponEquipmentComponent"));
	PawnExtensionComponent = CreateDefaultSubobject<UShooterPawnExtensionComponent>(TEXT("PawnExtensionComponent"));
	
	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(FName("OverheadWidget"));
	OverheadWidget->SetupAttachment(GetRootComponent());

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DeathBurst(
		TEXT("/Game/ShooterGameContent/Effects/Death/NS_Death_Burst.NS_Death_Burst"));
	DeathBurstEffect = DeathBurst.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DeathLanding(
		TEXT("/Game/ShooterGameContent/Effects/Death/NS_Death_GroundImpact.NS_Death_GroundImpact"));
	DeathLandingEffect = DeathLanding.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> LandingSound(
		TEXT("/Game/ShooterGameContent/Sound/Death/SW_Death_Landing.SW_Death_Landing"));
	DeathLandingSound = LandingSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundAttenuation> LandingAttenuation(
		TEXT("/Game/ShooterGameContent/Sound/Death/ATT_Death.ATT_Death"));
	DeathSoundAttenuation = LandingAttenuation.Object;
}

void APlayerCharacter::Move(const FVector2D& InputValue)
{
	if (IsDead()) return;
	if (MovementStateComponent != nullptr)
	{
		MovementStateComponent->HandleMoveInput(InputValue);
	}

	if (Controller == nullptr || InputValue.IsNearlyZero()) return;

	const FRotator ControlRotation = Controller->GetControlRotation();
	const FRotator YawRotation(0.f, ControlRotation.Yaw, 0.f);

	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	AddMovementInput(ForwardDirection, InputValue.Y);
	AddMovementInput(RightDirection, InputValue.X);
}

void APlayerCharacter::Look(const FVector2D& InputValue)
{
	if (IsDead()) return;
	if (Controller == nullptr || InputValue.IsNearlyZero()) return;

	const float SensitivityMultiplier = UShooterLocalSettings::Get()->GetLookSensitivityMultiplier();
	const float YawInput = InputValue.X * LookYawSensitivity * SensitivityMultiplier;
	const float PitchInput = InputValue.Y * LookPitchSensitivity * SensitivityMultiplier;

	AddControllerYawInput(YawInput);
	AddControllerPitchInput(PitchInput);
	LookSway = InputValue;
}

UAbilitySystemComponent* APlayerCharacter::GetAbilitySystemComponent() const
{
	const AShooterPlayerState* ShooterPlayerState = GetShooterPlayerState();
	return ShooterPlayerState != nullptr ? ShooterPlayerState->GetAbilitySystemComponent() : nullptr;
}

UAbilitySystemComponent* APlayerCharacter::GetShooterAbilitySystemComponent() const
{
	return GetAbilitySystemComponent();
}

AShooterWeaponEquipmentActor* APlayerCharacter::GetEquippedWeapon() const
{
	return WeaponEquipmentComponent != nullptr ? WeaponEquipmentComponent->GetEquippedWeapon() : nullptr;
}

UShooterInventoryComponent* APlayerCharacter::GetInventoryComponent() const
{
	const AShooterPlayerState* ShooterPlayerState = GetShooterPlayerState();
	return ShooterPlayerState != nullptr ? ShooterPlayerState->GetInventoryComponent() : nullptr;
}

UShooterInventoryComponent* APlayerCharacter::GetShooterInventoryComponent() const
{
	return GetInventoryComponent();
}

bool APlayerCharacter::IsAiming() const
{
	return CombatComponent != nullptr && CombatComponent->IsAiming();
}

bool APlayerCharacter::IsEquipped() const
{
	return WeaponEquipmentComponent != nullptr && WeaponEquipmentComponent->GetEquippedWeapon() != nullptr;
}

bool APlayerCharacter::IsSprinting() const
{
	return MovementStateComponent != nullptr && MovementStateComponent->IsSprinting();
}

bool APlayerCharacter::IsDead() const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent != nullptr && AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead);
}

void APlayerCharacter::HandleAimStateChanged(bool bIsNowAiming)
{
	UCharacterMovementComponent* MovementComponent = GetCharacterMovement();
	if (MovementComponent == nullptr)
	{
		return;
	}

	bUseControllerRotationYaw = true;
	MovementComponent->bOrientRotationToMovement = false;
}

void APlayerCharacter::HandleShooterAimStateChanged(bool bIsNowAiming)
{
	HandleAimStateChanged(bIsNowAiming);
}

void APlayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
}

void APlayerCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	if (PawnExtensionComponent != nullptr)
	{
		PawnExtensionComponent->CheckDefaultInitialization();
	}
}

void APlayerCharacter::UnPossessed()
{
	if (PawnExtensionComponent != nullptr)
	{
		PawnExtensionComponent->UninitializePawn();
	}
	Super::UnPossessed();
}

void APlayerCharacter::OnRep_Controller()
{
	Super::OnRep_Controller();
}

void APlayerCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	RefreshFirstPersonPresentation();

	if (PawnExtensionComponent != nullptr)
	{
		if (Controller == nullptr)
		{
			PawnExtensionComponent->UninitializePawn();
		}
		else
		{
			PawnExtensionComponent->HandleControllerChanged();
		}
	}
}

void APlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Override the serialized third-person spring-arm setup on the existing BP.
	FollowCamera->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	FollowCamera->SetRelativeRotation(FRotator::ZeroRotator);
	FollowCamera->bUsePawnControlRotation = true;
	FollowCamera->SetFieldOfView(100.f);
	FollowCamera->SetEnableFirstPersonFieldOfView(true);
	FollowCamera->SetFirstPersonFieldOfView(100.f);
	FollowCamera->SetEnableFirstPersonScale(true);
	FollowCamera->SetFirstPersonScale(0.25f);
	// Close view models must remain sharp regardless of the level's cinematic DOF.
	FollowCamera->PostProcessSettings.bOverride_DepthOfFieldEnabled = true;
	FollowCamera->PostProcessSettings.DepthOfFieldEnabled = false;
	CameraBoom->SetComponentTickEnabled(false);
	bUseControllerRotationYaw = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetMesh()->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// The configured view mesh contains only our character's arms, rebound to the
	// template skeleton. Replacing it with the world body loses that binding.
	for (int32 Index = 0; Index < GetMesh()->GetNumMaterials(); ++Index)
	{
		FirstPersonArms->SetMaterial(Index, GetMesh()->GetMaterial(Index));
	}
	ViewMeshLocation = FirstPersonMeshOffset;
	FirstPersonArms->SetRelativeLocation(ViewMeshLocation);
	FirstPersonArms->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	FirstPersonWeapon->AttachToComponent(FirstPersonArms, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("ik_hand_gun"));
	FirstPersonWeapon->SetRelativeTransform(FirstPersonWeaponTransform);
	FirstPersonMagazine->AttachToComponent(FirstPersonWeapon, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Magazine"));
	RefreshFirstPersonPresentation();

	if (HealthComponent != nullptr)
	{
		HealthComponent->OnHealthChanged.AddUniqueDynamic(this, &APlayerCharacter::HandleHealthChanged);
	}

	if (PawnExtensionComponent != nullptr)
	{
		PawnExtensionComponent->CheckDefaultInitialization();
	}
}

void APlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HealthComponent != nullptr)
	{
		HealthComponent->OnHealthChanged.RemoveDynamic(this, &APlayerCharacter::HandleHealthChanged);
	}

	if (PawnExtensionComponent != nullptr)
	{
		PawnExtensionComponent->UninitializePawn();
	}

	Super::EndPlay(EndPlayReason);
}

AShooterPlayerState* APlayerCharacter::GetShooterPlayerState() const
{
	return GetPlayerState<AShooterPlayerState>();
}

void APlayerCharacter::HandleHealthChanged(float OldValue, float NewValue)
{
	UE_LOG(LogShooterGame, Verbose, TEXT("%s health changed %.1f -> %.1f"), *GetName(), OldValue, NewValue);
}

void APlayerCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	if (!HasAuthority())
	{
		return;
	}

	UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	if (AbilitySystemComponent == nullptr || AbilitySystemComponent->GetAvatarActor() != this)
	{
		Super::FellOutOfWorld(DamageType);
		return;
	}

	// Keep the body available to the death camera instead of destroying it at KillZ.
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	if (AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead))
	{
		return;
	}

	FGameplayEventData DeathEvent;
	DeathEvent.EventTag = TAG_GameplayEvent_Death;
	DeathEvent.Target = this;
	DeathEvent.ContextHandle = AbilitySystemComponent->MakeEffectContext();
	DeathEvent.EventMagnitude = AbilitySystemComponent->GetNumericAttribute(UCombatAttributeSet::GetHealthAttribute());
	AbilitySystemComponent->SetNumericAttributeBase(UCombatAttributeSet::GetHealthAttribute(), 0.f);
	if (!IsActorBeingDestroyed() && AbilitySystemComponent->GetAvatarActor() == this)
	{
		// A direct attribute change does not execute IncomingDamage's death-event path.
		AbilitySystemComponent->HandleGameplayEvent(TAG_GameplayEvent_Death, &DeathEvent);
	}
}

void APlayerCharacter::ApplyDeathPresentation()
{
	if (bDeathHandled)
	{
		return;
	}

	bDeathHandled = true;
	bDeathGrounded = false;
	bDeathImpactPlayed = false;
	DeathStartedTime = GetWorld()->GetTimeSeconds();
	DeathCameraStartLocation = FollowCamera->GetComponentLocation();
	DeathCameraStartRotation = FollowCamera->GetComponentRotation();
	DeathCameraStartFOV = FollowCamera->FieldOfView;
	StopFirstPersonReload();
	RefreshFirstPersonPresentation();

	if (CombatComponent != nullptr)
	{
		CombatComponent->HandleOwnerDeath();
	}

	if (MovementStateComponent != nullptr)
	{
		MovementStateComponent->HandleOwnerDeath();
	}

	// An airborne victim keeps gravity and capsule floor collision until landing.
	bUseControllerRotationYaw = false;
	ConsumeMovementInputVector();
	GetMesh()->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
	GetMesh()->SetOwnerNoSee(false);
	OverheadWidget->SetVisibility(false);

	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		DisableInput(PlayerController);
	}

	PlayDeathMontage();
	UpdateDeathPresentation();
	if (GetNetMode() != NM_DedicatedServer && DeathBurstEffect != nullptr)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DeathBurstEffect,
			GetMesh()->GetSocketLocation(TEXT("spine_03")));
	}
}

void APlayerCharacter::PlayDeathMontage()
{
	if (DeathMontage == nullptr || GetMesh() == nullptr)
	{
		return;
	}

	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->Montage_Play(DeathMontage);
	}
}

void APlayerCharacter::UpdateDeathPresentation()
{
	if (!bDeathGrounded && !GetCharacterMovement()->IsFalling())
	{
		bDeathGrounded = true;
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (!bDeathGrounded || bDeathImpactPlayed)
	{
		return;
	}

	const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (DeathMontage != nullptr && Anim != nullptr && Anim->Montage_GetPosition(DeathMontage) >= DeathImpactAnimationTime)
	{
		bDeathImpactPlayed = true;
		PlayDeathLandingEffects();
	}
}

void APlayerCharacter::PlayDeathLandingEffects()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FVector Pelvis = GetMesh()->GetSocketLocation(TEXT("pelvis"));
	FHitResult GroundHit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeathLanding), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(GroundHit, Pelvis + FVector(0.f, 0.f, 40.f),
		Pelvis - FVector(0.f, 0.f, 150.f), ECC_Visibility, Query))
	{
		return;
	}

	if (DeathLandingEffect != nullptr)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DeathLandingEffect,
			GroundHit.ImpactPoint + GroundHit.ImpactNormal * 2.f,
			FRotationMatrix::MakeFromZ(GroundHit.ImpactNormal).Rotator(), FVector(0.75f));
	}
	if (DeathLandingSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathLandingSound, GroundHit.ImpactPoint,
			0.8f, 1.f, 0.f, DeathSoundAttenuation);
	}
}

void APlayerCharacter::RestoreAlivePresentation()
{
	bDeathHandled = false;
	bDeathGrounded = false;
	bDeathImpactPlayed = false;
	bUseControllerRotationYaw = true;
	GetMesh()->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	OverheadWidget->SetVisibility(true);
	RefreshFirstPersonPresentation();

	if (DeathMontage != nullptr && GetMesh() != nullptr)
	{
		if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
		{
			AnimInstance->Montage_Stop(0.1f, DeathMontage);
		}
	}

	if (CombatComponent != nullptr)
	{
		CombatComponent->HandleOwnerRespawn();
	}

	if (UCharacterMovementComponent* MovementComponent = GetCharacterMovement())
	{
		MovementComponent->SetMovementMode(MOVE_Walking);
	}

	if (UCapsuleComponent* CharacterCapsule = GetCapsuleComponent())
	{
		CharacterCapsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	if (IsLocallyControlled())
	{
		if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
		{
			EnableInput(PlayerController);
		}
	}

}

FVector APlayerCharacter::GetPawnViewLocation() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BaseEyeHeight + CrouchCameraOffset);
}

void APlayerCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float PreviousEyeHeight = BaseEyeHeight;
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	CrouchCameraOffset += PreviousEyeHeight - BaseEyeHeight;
	if (GetCharacterMovement()->bCrouchMaintainsBaseLocation)
	{
		CrouchCameraOffset += HalfHeightAdjust;
	}
	FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + CrouchCameraOffset));
}

void APlayerCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	const float PreviousEyeHeight = BaseEyeHeight;
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	CrouchCameraOffset += PreviousEyeHeight - BaseEyeHeight;
	if (GetCharacterMovement()->bCrouchMaintainsBaseLocation)
	{
		CrouchCameraOffset -= HalfHeightAdjust;
	}
	FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + CrouchCameraOffset));
}

void APlayerCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (bDeathHandled)
	{
		CalcDeathCamera(OutResult);
		return;
	}
	// First-person rendering compresses mesh depth by 0.25. The default 10 cm
	// near plane clips away the hands and weapon; override it for this view only.
	OutResult.PerspectiveNearClipPlane = 0.25f;
}

void APlayerCharacter::CalcDeathCamera(FMinimalViewInfo& OutResult) const
{
	const float Progress = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathStartedTime) / 0.85f, 0.f, 1.f);
	const float Blend = FMath::SmoothStep(0.f, 1.f, Progress);
	const FVector Focus = GetMesh()->GetSocketLocation(TEXT("pelvis")) + FVector(0.f, 0.f, 25.f);
	const FVector Desired = Focus - GetActorForwardVector() * 260.f
		+ GetActorRightVector() * 130.f + FVector(0.f, 0.f, 145.f);
	FVector Location = FMath::Lerp(DeathCameraStartLocation, Desired, Blend);
	FHitResult CameraHit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DeathCamera), false, this);
	if (GetWorld()->SweepSingleByChannel(CameraHit, Focus, Location, FQuat::Identity,
		ECC_Camera, FCollisionShape::MakeSphere(12.f), Query))
	{
		Location = CameraHit.Location;
	}
	OutResult.Location = Location;
	OutResult.Rotation = FQuat::Slerp(DeathCameraStartRotation.Quaternion(),
		(Focus - Location).Rotation().Quaternion(), Blend).Rotator();
	OutResult.FOV = FMath::Lerp(DeathCameraStartFOV, 72.f, Blend);
	OutResult.bUseFirstPersonParameters = false;
	OutResult.PerspectiveNearClipPlane = 5.f;
	OutResult.PostProcessBlendWeight = 1.f;
	OutResult.PostProcessSettings.bOverride_ColorSaturation = true;
	OutResult.PostProcessSettings.ColorSaturation = FVector4(0.75f, 0.75f, 0.75f, 1.f);
	OutResult.PostProcessSettings.bOverride_VignetteIntensity = true;
	OutResult.PostProcessSettings.VignetteIntensity = 0.45f;
}

void APlayerCharacter::RefreshFirstPersonPresentation()
{
	const bool bShowView = IsLocallyControlled() && !bDeathHandled && IsEquipped();
	FirstPersonArms->SetVisibility(bShowView);
	FirstPersonWeapon->SetVisibility(bShowView, true);
	FirstPersonArms->SetComponentTickEnabled(bShowView);
	FirstPersonWeapon->SetComponentTickEnabled(bShowView);
	if (AShooterWeaponEquipmentActor* Weapon = GetEquippedWeapon())
	{
		Weapon->GetWeaponMesh()->SetOwnerNoSee(true);
	}
}

void APlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDeathHandled)
	{
		UpdateDeathPresentation();
		return;
	}
	// Smooth only the stance offset, so falling and ordinary movement stay responsive.
	// Update on the server too: its aim traces use this same camera position.
	CrouchCameraOffset = FMath::FInterpTo(CrouchCameraOffset, 0.f, DeltaSeconds, CrouchCameraInterpSpeed);
	FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight + CrouchCameraOffset));
	if (!IsLocallyControlled() || bDeathHandled)
	{
		return;
	}

	AimBlend = FMath::FInterpTo(AimBlend, IsAiming() ? 1.f : 0.f, DeltaSeconds, 12.f);
	FollowCamera->SetFieldOfView(FMath::Lerp(100.f, 70.f, AimBlend));
	FollowCamera->SetFirstPersonFieldOfView(FMath::Lerp(100.f, 70.f, AimBlend));
	ViewMeshLocation = FMath::VInterpTo(ViewMeshLocation, FMath::Lerp(FirstPersonMeshOffset, FirstPersonAimOffset, AimBlend), DeltaSeconds, 12.f);
	WeaponRecoil = FMath::FInterpTo(WeaponRecoil, 0.f, DeltaSeconds, 12.f);
	LookSway = FMath::Vector2DInterpTo(LookSway, FVector2D::ZeroVector, DeltaSeconds, 10.f);
	FirstPersonArms->SetRelativeLocation(ViewMeshLocation + FVector(-WeaponRecoil * 2.f, -LookSway.X * 0.15f, LookSway.Y * 0.15f));
	FirstPersonArms->SetRelativeRotation(FRotator(WeaponRecoil, -90.f - LookSway.X * 0.15f, -LookSway.Y * 0.15f));
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		const float RecoilStep = FMath::FInterpTo(0.f, CameraRecoil, DeltaSeconds, 25.f);
		CameraRecoil -= RecoilStep;
		FRotator Rotation = PlayerController->GetControlRotation();
		const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager;
		Rotation.Pitch = FMath::ClampAngle(Rotation.Pitch + RecoilStep,
			CameraManager != nullptr ? CameraManager->ViewPitchMin : -89.f,
			CameraManager != nullptr ? CameraManager->ViewPitchMax : 89.f);
		PlayerController->SetControlRotation(Rotation);
	}
}

void APlayerCharacter::PlayFirstPersonFire()
{
	if (!IsLocallyControlled() || bDeathHandled)
	{
		return;
	}
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (AShooterHUD* HUD = PlayerController->GetHUD<AShooterHUD>())
		{
			HUD->NotifyWeaponFired();
		}
	}
	WeaponRecoil = FMath::Min(WeaponRecoil + (IsAiming() ? AimedWeaponRecoilPerShot : WeaponRecoilPerShot), 8.f);
	CameraRecoil = FMath::Min(CameraRecoil + (IsAiming() ? AimedCameraRecoilPerShot : CameraRecoilPerShot), 8.f);
	UAnimMontage* FireMontage = IsAiming() ? FirstPersonAimedFireMontage : FirstPersonFireMontage;
	if (UAnimInstance* Anim = FirstPersonArms->GetAnimInstance(); Anim != nullptr && FireMontage != nullptr)
	{
		Anim->Montage_Play(FireMontage);
	}
	if (FirstPersonWeaponFire != nullptr)
	{
		FirstPersonWeapon->PlayAnimation(FirstPersonWeaponFire, false);
	}
}

float APlayerCharacter::GetReloadDuration() const
{
	return FirstPersonReloadMontage != nullptr ? FirstPersonReloadMontage->GetPlayLength() : 0.f;
}

void APlayerCharacter::PlayFirstPersonReload(float ElapsedSeconds)
{
	if (!IsLocallyControlled() || bDeathHandled)
	{
		return;
	}
	if (UAnimInstance* Anim = FirstPersonArms->GetAnimInstance(); Anim != nullptr && FirstPersonReloadMontage != nullptr)
	{
		Anim->Montage_Play(FirstPersonReloadMontage, 1.f, EMontagePlayReturnType::MontageLength, ElapsedSeconds);
	}
	if (FirstPersonWeaponReload != nullptr)
	{
		FirstPersonWeapon->PlayAnimation(FirstPersonWeaponReload, false);
		FirstPersonWeapon->SetPosition(ElapsedSeconds);
	}
}

void APlayerCharacter::StopFirstPersonReload()
{
	if (UAnimInstance* Anim = FirstPersonArms->GetAnimInstance(); Anim != nullptr && FirstPersonReloadMontage != nullptr)
	{
		Anim->Montage_Stop(0.15f, FirstPersonReloadMontage);
	}
	FirstPersonWeapon->Stop();
	FirstPersonWeapon->SetPosition(0.f);
}
