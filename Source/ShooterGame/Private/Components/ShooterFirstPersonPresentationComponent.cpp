#include "Components/ShooterFirstPersonPresentationComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Character/PlayerCharacter.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/ShooterPlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HUD/ShooterHUD.h"
#include "GameFramework/SpringArmComponent.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"

UShooterFirstPersonPresentationComponent::UShooterFirstPersonPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UShooterFirstPersonPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	BindCombatComponent();
	RefreshReloadPresentation();
}

void UShooterFirstPersonPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UShooterCombatComponent* CombatComponent = BoundCombatComponent.Get())
	{
		CombatComponent->OnReloadStateChanged.Remove(ReloadStateChangedDelegateHandle);
	}
	BoundCombatComponent.Reset();
	ReloadStateChangedDelegateHandle.Reset();
	StopReloadPresentation();
	Super::EndPlay(EndPlayReason);
}

void UShooterFirstPersonPresentationComponent::InitializePresentation()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (Pawn == nullptr)
	{
		return;
	}

	UCameraComponent* FollowCamera = Pawn->FollowCamera;
	FollowCamera->AttachToComponent(Pawn->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	FollowCamera->SetRelativeLocation(FVector(0.f, 0.f, Pawn->BaseEyeHeight));
	FollowCamera->SetRelativeRotation(FRotator::ZeroRotator);
	FollowCamera->bUsePawnControlRotation = true;
	FollowCamera->SetFieldOfView(100.f);
	FollowCamera->SetEnableFirstPersonFieldOfView(true);
	FollowCamera->SetFirstPersonFieldOfView(100.f);
	FollowCamera->SetEnableFirstPersonScale(true);
	FollowCamera->SetFirstPersonScale(0.25f);
	FollowCamera->PostProcessSettings.bOverride_DepthOfFieldEnabled = true;
	FollowCamera->PostProcessSettings.DepthOfFieldEnabled = false;
	Pawn->CameraBoom->SetComponentTickEnabled(false);

	Pawn->GetMesh()->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	Pawn->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	for (int32 Index = 0; Index < Pawn->GetMesh()->GetNumMaterials(); ++Index)
	{
		Pawn->FirstPersonArms->SetMaterial(Index, Pawn->GetMesh()->GetMaterial(Index));
	}

	ViewMeshLocation = Pawn->FirstPersonMeshOffset;
	Pawn->FirstPersonArms->SetRelativeLocation(ViewMeshLocation);
	Pawn->FirstPersonArms->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	Pawn->FirstPersonWeapon->AttachToComponent(
		Pawn->FirstPersonArms, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("ik_hand_gun"));
	Pawn->FirstPersonWeapon->SetRelativeTransform(Pawn->FirstPersonWeaponTransform);
	Pawn->FirstPersonMagazine->AttachToComponent(
		Pawn->FirstPersonWeapon, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Magazine"));

	bPresentationInitialized = true;
	BindCombatComponent();
	RefreshPresentation();
	RefreshReloadPresentation();
}

void UShooterFirstPersonPresentationComponent::RefreshPresentation()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (Pawn == nullptr)
	{
		return;
	}

	const bool bShowView = Pawn->IsLocallyControlled() && !Pawn->bDeathHandled && Pawn->IsEquipped();
	Pawn->FirstPersonArms->SetVisibility(bShowView);
	Pawn->FirstPersonWeapon->SetVisibility(bShowView, true);
	Pawn->FirstPersonArms->SetComponentTickEnabled(bShowView);
	Pawn->FirstPersonWeapon->SetComponentTickEnabled(bShowView);
	SetComponentTickEnabled(bShowView);
	if (AShooterWeaponEquipmentActor* Weapon = Pawn->GetEquippedWeapon())
	{
		Weapon->GetWeaponMesh()->SetOwnerNoSee(true);
	}

	if (!bShowView)
	{
		StopReloadPresentation();
	}
	else
	{
		RefreshReloadPresentation();
	}
}

void UShooterFirstPersonPresentationComponent::SetLookInput(const FVector2D& InputValue)
{
	LookSway = InputValue;
}

USkeletalMeshComponent* UShooterFirstPersonPresentationComponent::GetFirstPersonWeapon() const
{
	const APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	return Pawn != nullptr ? Pawn->FirstPersonWeapon : nullptr;
}

void UShooterFirstPersonPresentationComponent::PlayConfirmedFire()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (Pawn == nullptr || !Pawn->IsLocallyControlled() || Pawn->bDeathHandled)
	{
		return;
	}

	if (APlayerController* PlayerController = Cast<APlayerController>(Pawn->GetController()))
	{
		if (AShooterHUD* HUD = PlayerController->GetHUD<AShooterHUD>())
		{
			HUD->NotifyWeaponFired();
		}
	}

	WeaponRecoil = FMath::Min(WeaponRecoil + (Pawn->IsAiming()
		? Pawn->AimedWeaponRecoilPerShot : Pawn->WeaponRecoilPerShot), 8.f);
	CameraRecoil = FMath::Min(CameraRecoil + (Pawn->IsAiming()
		? Pawn->AimedCameraRecoilPerShot : Pawn->CameraRecoilPerShot), 8.f);
	UAnimMontage* FireMontage = Pawn->IsAiming()
		? Pawn->FirstPersonAimedFireMontage : Pawn->FirstPersonFireMontage;
	if (UAnimInstance* Anim = Pawn->FirstPersonArms->GetAnimInstance(); Anim != nullptr && FireMontage != nullptr)
	{
		Anim->Montage_Play(FireMontage);
	}
	if (Pawn->FirstPersonWeaponFire != nullptr)
	{
		Pawn->FirstPersonWeapon->PlayAnimation(Pawn->FirstPersonWeaponFire, false);
	}
}

void UShooterFirstPersonPresentationComponent::StopReloadPresentation()
{
	if (!bReloadPresentationActive)
	{
		return;
	}
	// Revoke this playback before Montage_Stop can invoke animation callbacks.
	PresentedReloadSequence = 0;
	bReloadPresentationActive = false;
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (Pawn != nullptr)
	{
		if (UAnimSingleNodeInstance* WeaponAnim = Pawn->FirstPersonWeapon->GetSingleNodeInstance();
			WeaponAnim != nullptr && Pawn->FirstPersonWeaponReload != nullptr
			&& WeaponAnim->GetAnimationAsset() == Pawn->FirstPersonWeaponReload)
		{
			Pawn->FirstPersonWeapon->Stop();
			Pawn->FirstPersonWeapon->SetPosition(0.f, false);
		}
		if (UAnimInstance* Anim = Pawn->FirstPersonArms->GetAnimInstance();
			Anim != nullptr && Pawn->FirstPersonReloadMontage != nullptr)
		{
			Anim->Montage_Stop(0.15f, Pawn->FirstPersonReloadMontage);
		}
	}
}

void UShooterFirstPersonPresentationComponent::TickComponent(
	float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (Pawn == nullptr || !Pawn->IsLocallyControlled() || Pawn->bDeathHandled)
	{
		return;
	}

	AimBlend = FMath::FInterpTo(AimBlend, Pawn->IsAiming() ? 1.f : 0.f, DeltaSeconds, 12.f);
	Pawn->FollowCamera->SetFieldOfView(FMath::Lerp(100.f, 70.f, AimBlend));
	Pawn->FollowCamera->SetFirstPersonFieldOfView(FMath::Lerp(100.f, 70.f, AimBlend));
	ViewMeshLocation = FMath::VInterpTo(ViewMeshLocation,
		FMath::Lerp(Pawn->FirstPersonMeshOffset, Pawn->FirstPersonAimOffset, AimBlend), DeltaSeconds, 12.f);
	WeaponRecoil = FMath::FInterpTo(WeaponRecoil, 0.f, DeltaSeconds, 12.f);
	LookSway = FMath::Vector2DInterpTo(LookSway, FVector2D::ZeroVector, DeltaSeconds, 10.f);
	Pawn->FirstPersonArms->SetRelativeLocation(
		ViewMeshLocation + FVector(-WeaponRecoil * 2.f, -LookSway.X * 0.15f, LookSway.Y * 0.15f));
	Pawn->FirstPersonArms->SetRelativeRotation(
		FRotator(WeaponRecoil, -90.f - LookSway.X * 0.15f, -LookSway.Y * 0.15f));
	if (APlayerController* PlayerController = Cast<APlayerController>(Pawn->GetController()))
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

void UShooterFirstPersonPresentationComponent::BindCombatComponent()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	UShooterCombatComponent* CombatComponent = Pawn != nullptr ? Pawn->GetCombatComponent() : nullptr;
	if (BoundCombatComponent.Get() == CombatComponent)
	{
		return;
	}
	if (UShooterCombatComponent* PreviousCombatComponent = BoundCombatComponent.Get())
	{
		PreviousCombatComponent->OnReloadStateChanged.Remove(ReloadStateChangedDelegateHandle);
	}
	BoundCombatComponent = CombatComponent;
	ReloadStateChangedDelegateHandle.Reset();
	if (CombatComponent != nullptr)
	{
		ReloadStateChangedDelegateHandle = CombatComponent->OnReloadStateChanged.AddUObject(
			this, &UShooterFirstPersonPresentationComponent::HandleReloadStateChanged);
	}
}

void UShooterFirstPersonPresentationComponent::HandleReloadStateChanged()
{
	RefreshReloadPresentation();
}

bool UShooterFirstPersonPresentationComponent::CanPresentReload(const APlayerCharacter* Pawn) const
{
	if (Pawn == nullptr || !Pawn->IsLocallyControlled() || Pawn->bDeathHandled || !Pawn->IsEquipped())
	{
		return false;
	}
	const UShooterPawnExtensionComponent* Extension = Pawn->GetPawnExtensionComponent();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return Extension != nullptr && Extension->IsGameplayReady()
		&& Pawn->FirstPersonArms->IsComponentTickEnabled()
		&& Pawn->FirstPersonWeapon->IsComponentTickEnabled()
		&& (GameState == nullptr || !GameState->HasMatchEnded());
}

void UShooterFirstPersonPresentationComponent::RefreshReloadPresentation()
{
	if (!bPresentationInitialized)
	{
		return;
	}
	BindCombatComponent();
	UShooterCombatComponent* CombatComponent = BoundCombatComponent.Get();
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (CombatComponent == nullptr || Pawn == nullptr || !CombatComponent->IsReloading())
	{
		StopReloadPresentation();
		return;
	}

	const FShooterReloadState& ReloadState = CombatComponent->GetReloadState();
	// Equipment and Pawn bindings can arrive after the replicated reload state.
	if (!CanPresentReload(Pawn))
	{
		StopReloadPresentation();
		return;
	}
	const float ReloadStartServerTime = ReloadState.StartServerTime;
	const float ReloadDurationSeconds = ReloadState.DurationSeconds;
	const uint32 ReloadSequence = ReloadState.Sequence;
	if (bReloadPresentationActive && PresentedReloadSequence == ReloadSequence)
	{
		return;
	}

	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const float ServerTime = GameState != nullptr
		? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const float ElapsedSeconds = FMath::Max(0.f, ServerTime - ReloadStartServerTime);
	StopReloadPresentation();
	if (bReloadPresentationActive || ElapsedSeconds >= ReloadDurationSeconds
		|| !IsValid(Pawn) || Pawn->IsActorBeingDestroyed()
		|| BoundCombatComponent.Get() != CombatComponent || !CombatComponent->IsReloading()
		|| CombatComponent->GetReloadState().Sequence != ReloadSequence
		|| CombatComponent->GetReloadState().StartServerTime != ReloadStartServerTime
		|| !CanPresentReload(Pawn))
	{
		return;
	}

	PresentedReloadSequence = ReloadSequence;
	bReloadPresentationActive = true;
	if (Pawn->FirstPersonReloadMontage != nullptr)
	{
		const float PlayRate = Pawn->FirstPersonReloadMontage->GetPlayLength() / ReloadDurationSeconds;
		if (PlayRate > 0.f)
		{
			const float StartPosition = FMath::Clamp(
				ElapsedSeconds * PlayRate, 0.f, Pawn->FirstPersonReloadMontage->GetPlayLength());
			if (UAnimInstance* Anim = Pawn->FirstPersonArms->GetAnimInstance())
			{
				Anim->Montage_Play(Pawn->FirstPersonReloadMontage, PlayRate,
					EMontagePlayReturnType::MontageLength, StartPosition);
			}
		}
	}
	if (!bReloadPresentationActive || !IsValid(Pawn) || Pawn->IsActorBeingDestroyed()
		|| !CombatComponent->IsReloading() || CombatComponent->GetReloadState().Sequence != ReloadSequence
		|| CombatComponent->GetReloadState().StartServerTime != ReloadStartServerTime)
	{
		return;
	}
	if (Pawn->FirstPersonWeaponReload != nullptr)
	{
		const float PlayRate = Pawn->FirstPersonWeaponReload->GetPlayLength() / ReloadDurationSeconds;
		if (PlayRate > 0.f)
		{
			const float StartPosition = FMath::Clamp(
				ElapsedSeconds * PlayRate, 0.f, Pawn->FirstPersonWeaponReload->GetPlayLength());
			Pawn->FirstPersonWeapon->PlayAnimation(Pawn->FirstPersonWeaponReload, false);
			Pawn->FirstPersonWeapon->SetPlayRate(PlayRate);
			Pawn->FirstPersonWeapon->SetPosition(StartPosition);
		}
	}
}
