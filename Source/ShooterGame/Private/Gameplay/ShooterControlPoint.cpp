#include "Gameplay/ShooterControlPoint.h"

#include "Character/PlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameMode/ShooterGameMode.h"
#include "GameState/ShooterGameState.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PlayerState/ShooterPlayerState.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace ShooterControlPoint
{
	const FName PlatformColorParameter(TEXT("Color_Multiplier"));
	constexpr float EmptyBreathPeriod = 4.f;
	constexpr float ContestedPulsePeriod = 0.9f;
}

AShooterControlPoint::AShooterControlPoint()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	SetReplicateMovement(false);

	CaptureVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("CaptureVolume"));
	SetRootComponent(CaptureVolume);
	CaptureVolume->InitBoxExtent(FVector(400.f, 400.f, 150.f));
	// ControlPoint object channel in DefaultEngine.ini; weapon object queries exclude it.
	CaptureVolume->SetCollisionObjectType(ECC_GameTraceChannel1);
	CaptureVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CaptureVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	CaptureVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CaptureVolume->SetGenerateOverlapEvents(true);
	CaptureVolume->ShapeColor = FColor::Cyan;
	CaptureVolume->SetHiddenInGame(true);

	PlatformMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlatformMesh"));
	PlatformMesh->SetupAttachment(CaptureVolume);
	PlatformMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlatformMesh->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlatformAsset(
		TEXT("/Game/LearningKit_Games/Assets/Architecture/Platform/SM_Platform_M_A.SM_Platform_M_A"));
	PlatformMesh->SetStaticMesh(PlatformAsset.Object);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PlatformMaterialAsset(
		TEXT("/Game/LearningKit_Games/Assets/Architecture/Platform/Material/MI_Platform_M_A.MI_Platform_M_A"));
	PlatformMesh->SetMaterial(0, PlatformMaterialAsset.Object);

	ObjectiveMarkerRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ObjectiveMarkerRoot"));
	ObjectiveMarkerRoot->SetupAttachment(CaptureVolume);
	ObjectiveMarkerRoot->SetRelativeLocation(FVector(0.f, 0.f, 330.f));

	ObjectiveLetter = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ObjectiveLetter"));
	ObjectiveLetter->SetupAttachment(ObjectiveMarkerRoot);
	ObjectiveLetter->SetText(FText::AsCultureInvariant(TEXT("A")));
	ObjectiveLetter->SetHorizontalAlignment(EHTA_Center);
	ObjectiveLetter->SetVerticalAlignment(EVRTA_TextCenter);
	ObjectiveLetter->SetWorldSize(76.f);
	ObjectiveLetter->SetCastShadow(false);
	ObjectiveLetter->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObjectiveLetter->SetCanEverAffectNavigation(false);

	ObjectiveStatus = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ObjectiveStatus"));
	ObjectiveStatus->SetupAttachment(ObjectiveMarkerRoot);
	ObjectiveStatus->SetRelativeLocation(FVector(0.f, 0.f, -56.f));
	ObjectiveStatus->SetText(FText::AsCultureInvariant(TEXT("CAPTURE")));
	ObjectiveStatus->SetHorizontalAlignment(EHTA_Center);
	ObjectiveStatus->SetVerticalAlignment(EVRTA_TextCenter);
	ObjectiveStatus->SetWorldSize(28.f);
	ObjectiveStatus->SetHorizSpacingAdjust(1.f);
	ObjectiveStatus->SetCastShadow(false);
	ObjectiveStatus->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ObjectiveStatus->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<USoundBase> StateChangeSoundAsset(
		TEXT("/Game/LearningKit_Games/Assets/SFX/SFX_Chime_06A.SFX_Chime_06A"));
	StateChangeSound = StateChangeSoundAsset.Object;
	StateChangeAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("StateChangeAttenuation"));
	StateChangeAttenuation->Attenuation.AttenuationShapeExtents = FVector(600.f);
	StateChangeAttenuation->Attenuation.FalloffDistance = 1200.f;
}

void AShooterControlPoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdatePresentation(DeltaSeconds);
	UpdateObjectiveMarkerView();
}

void AShooterControlPoint::UpdateObjectiveMarkerView() const
{
	APlayerController* LocalController = UGameplayStatics::GetPlayerController(this, 0);
	if (LocalController == nullptr || !LocalController->IsLocalController())
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	LocalController->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector ToViewer = ViewLocation - ObjectiveMarkerRoot->GetComponentLocation();
	ObjectiveMarkerRoot->SetWorldRotation(ToViewer.Rotation());
	// Maintain legibility from the outer islands without filling the view up close.
	const float MarkerScale = FMath::Clamp(ToViewer.Size() / 2400.f, 0.55f, 2.f);
	ObjectiveMarkerRoot->SetWorldScale3D(FVector(MarkerScale));
}

void AShooterControlPoint::BeginPlay()
{
	Super::BeginPlay();
	CaptureVolume->SetHiddenInGame(true);
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
	}
	else
	{
		PlatformMaterial = PlatformMesh->CreateDynamicMaterialInstance(0);
		FShooterControlPointState InitialPresentation;
		ApplyPresentation(InitialPresentation, nullptr);
		SetActorTickEnabled(true);
	}

	if (!HasAuthority())
	{
		return;
	}

	CaptureVolume->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	CaptureVolume->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);

	// Overlaps can already exist before delegates are bound.
	TArray<UPrimitiveComponent*> Components;
	CaptureVolume->GetOverlappingComponents(Components);
	for (UPrimitiveComponent* Component : Components)
	{
		APlayerCharacter* Character = Cast<APlayerCharacter>(Component->GetOwner());
		if (Character != nullptr && Component == Character->GetCapsuleComponent())
		{
			TrackCharacter(Character);
		}
	}

	if (AShooterGameMode* GameMode = GetWorld()->GetAuthGameMode<AShooterGameMode>())
	{
		GameMode->RegisterControlPoint(this);
	}
}

AShooterPlayerState* AShooterControlPoint::GetLocalPlayerState() const
{
	APlayerController* LocalPlayerController = UGameplayStatics::GetPlayerController(this, 0);
	return LocalPlayerController != nullptr
		? LocalPlayerController->GetPlayerState<AShooterPlayerState>()
		: nullptr;
}

void AShooterControlPoint::UpdatePresentation(float DeltaSeconds)
{
	PresentationTimeSeconds += DeltaSeconds;
	const AShooterGameState* GameState = GetWorld()->GetGameState<AShooterGameState>();
	if (GameState == nullptr)
	{
		UpdatePresentationMaterials(PresentationTimeSeconds);
		return;
	}

	const FShooterControlPointState CurrentState = GameState->GetControlPointState();
	if (!CurrentState.bIsInitialized)
	{
		UpdatePresentationMaterials(PresentationTimeSeconds);
		return;
	}

	AShooterPlayerState* CurrentSolePlayer = CurrentState.SolePlayer.Get();
	const bool bIsFirstSnapshot = !bHasObservedControlPointState;
	const bool bStatusChanged = !bIsFirstSnapshot && CurrentState.Status != LastObservedStatus;
	const bool bHeldOwnerChanged = !bIsFirstSnapshot
		&& LastObservedStatus == EShooterControlPointStatus::Held
		&& CurrentState.Status == EShooterControlPointStatus::Held
		&& bHasResolvedObservedSolePlayer
		&& IsValid(CurrentSolePlayer)
		&& !LastObservedSolePlayer.HasSameIndexAndSerialNumber(
			TWeakObjectPtr<AShooterPlayerState>(CurrentSolePlayer));

	if (bStatusChanged || bHeldOwnerChanged)
	{
		if (StateChangeSound != nullptr)
		{
			UGameplayStatics::PlaySoundAtLocation(
				this, StateChangeSound, GetActorLocation(), 0.65f, 1.f, 0.f, StateChangeAttenuation);
		}
	}

	if (bIsFirstSnapshot || bStatusChanged)
	{
		LastObservedSolePlayer.Reset();
		bHasResolvedObservedSolePlayer = false;
	}
	if (CurrentState.Status == EShooterControlPointStatus::Held && IsValid(CurrentSolePlayer))
	{
		LastObservedSolePlayer = CurrentSolePlayer;
		bHasResolvedObservedSolePlayer = true;
	}
	else if (CurrentState.Status != EShooterControlPointStatus::Held)
	{
		LastObservedSolePlayer.Reset();
		bHasResolvedObservedSolePlayer = false;
	}
	LastObservedStatus = CurrentState.Status;
	bHasObservedControlPointState = true;

	AShooterPlayerState* LocalPlayerState = GetLocalPlayerState();
	const bool bCanResolvePresentation = CurrentState.Status != EShooterControlPointStatus::Held
		|| (IsValid(CurrentSolePlayer) && IsValid(LocalPlayerState));
	if (bCanResolvePresentation)
	{
		const bool bPresentationChanged = !bHasAppliedPresentation
			|| PresentedStatus != CurrentState.Status
			|| (CurrentState.Status == EShooterControlPointStatus::Held
				&& (LastPresentedSolePlayer.Get() != CurrentSolePlayer
					|| LastPresentedLocalPlayer.Get() != LocalPlayerState));
		if (bPresentationChanged)
		{
			ApplyPresentation(CurrentState, LocalPlayerState);
		}
	}

	UpdatePresentationMaterials(PresentationTimeSeconds);
}

void AShooterControlPoint::ApplyPresentation(
	const FShooterControlPointState& State, AShooterPlayerState* LocalPlayerState)
{
	switch (State.Status)
	{
	case EShooterControlPointStatus::Empty:
		PresentationColor = FLinearColor::FromSRGBColor(FColor(228, 234, 242));
		ObjectiveStatus->SetText(FText::AsCultureInvariant(TEXT("CAPTURE")));
		break;
	case EShooterControlPointStatus::Held:
		if (!IsValid(State.SolePlayer.Get()) || !IsValid(LocalPlayerState))
		{
			return;
		}
		if (State.SolePlayer.Get() == LocalPlayerState)
		{
			PresentationColor = FLinearColor::FromSRGBColor(FColor(20, 218, 255));
			ObjectiveStatus->SetText(FText::AsCultureInvariant(TEXT("SECURED")));
		}
		else
		{
			PresentationColor = FLinearColor::FromSRGBColor(FColor(255, 74, 28));
			ObjectiveStatus->SetText(FText::AsCultureInvariant(TEXT("ENEMY CONTROL")));
		}
		break;
	case EShooterControlPointStatus::Contested:
		PresentationColor = FLinearColor::FromSRGBColor(FColor(255, 213, 16));
		ObjectiveStatus->SetText(FText::AsCultureInvariant(TEXT("CONTESTED")));
		break;
	default:
		return;
	}

	ObjectiveLetter->SetTextRenderColor(PresentationColor.ToFColorSRGB());
	ObjectiveStatus->SetTextRenderColor(PresentationColor.ToFColorSRGB());
	PresentedStatus = State.Status;
	LastPresentedSolePlayer = State.Status == EShooterControlPointStatus::Held
		? State.SolePlayer.Get()
		: nullptr;
	LastPresentedLocalPlayer = State.Status == EShooterControlPointStatus::Held
		? LocalPlayerState
		: nullptr;
	bHasAppliedPresentation = true;
	UpdatePresentationMaterials(PresentationTimeSeconds);
}

void AShooterControlPoint::UpdatePresentationMaterials(float WorldTimeSeconds) const
{
	float Brightness = 1.f;
	if (PresentedStatus == EShooterControlPointStatus::Empty)
	{
		const float Breath = 0.5f + 0.5f * FMath::Sin(
			WorldTimeSeconds * 2.f * PI / ShooterControlPoint::EmptyBreathPeriod);
		Brightness = FMath::Lerp(0.55f, 1.f, Breath);
	}
	else if (PresentedStatus == EShooterControlPointStatus::Contested)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(
			WorldTimeSeconds * 2.f * PI / ShooterControlPoint::ContestedPulsePeriod);
		Brightness = FMath::Lerp(0.65f, 1.35f, Pulse);
	}

	if (PlatformMaterial != nullptr)
	{
		FLinearColor PlatformColor = PresentationColor * Brightness;
		PlatformColor.A = PresentationColor.A;
		PlatformMaterial->SetVectorParameterValue(ShooterControlPoint::PlatformColorParameter, PlatformColor);
	}
}

void AShooterControlPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		CaptureVolume->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
		CaptureVolume->OnComponentEndOverlap.RemoveDynamic(this, &ThisClass::HandleEndOverlap);
		for (const TWeakObjectPtr<APlayerCharacter>& Character : OverlappingCharacters)
		{
			if (Character.IsValid())
			{
				Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCharacterEndPlay);
			}
		}
		OverlappingCharacters.Reset();
		if (AShooterGameMode* GameMode = GetWorld()->GetAuthGameMode<AShooterGameMode>())
		{
			GameMode->UnregisterControlPoint(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

FShooterControlPointState AShooterControlPoint::EvaluateOccupancy() const
{
	check(HasAuthority());
	
	TArray<APlayerCharacter*> Characters;
	GetOverlappingCharacters(Characters);
	
	TSet<AShooterPlayerState*> LivingPlayers;
	
	for (APlayerCharacter* Character : Characters)
	{
		AShooterPlayerState* PlayerState =
			Character->GetPlayerState<AShooterPlayerState>();

		const UShooterPawnExtensionComponent* Extension =
			Character->GetPawnExtensionComponent();

		if (PlayerState == nullptr
			|| PlayerState->GetPawn() != Character
			|| Character->GetController() == nullptr
			|| Extension == nullptr
			|| !Extension->IsGameplayReady()
			|| Character->IsDead())
		{
			continue;
		}

		LivingPlayers.Add(PlayerState);
	}
	
	FShooterControlPointState ControlPointState;

	if (LivingPlayers.Num() == 1)
	{
		ControlPointState.Status = EShooterControlPointStatus::Held;
		ControlPointState.SolePlayer = *LivingPlayers.CreateConstIterator();
	}
	else if (LivingPlayers.Num() > 1)
	{
		ControlPointState.Status = EShooterControlPointStatus::Contested;
	}

	return ControlPointState;
}

void AShooterControlPoint::GetOverlappingCharacters(TArray<APlayerCharacter*>& OutCharacters) const
{
	OutCharacters.Reset();
	for (const TWeakObjectPtr<APlayerCharacter>& Character : OverlappingCharacters)
	{
		if (Character.IsValid())
		{
			OutCharacters.Add(Character.Get());
		}
	}
}

void AShooterControlPoint::TrackCharacter(APlayerCharacter* Character)
{
	if (!OverlappingCharacters.Contains(Character))
	{
		// Record membership before subscribing to another Actor's lifecycle.
		OverlappingCharacters.Add(Character);
		Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandleCharacterEndPlay);
	}
}

void AShooterControlPoint::RemoveCharacter(APlayerCharacter* Character)
{
	check(HasAuthority());
	if (Character != nullptr && OverlappingCharacters.Remove(Character) > 0)
	{
		Character->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleCharacterEndPlay);
		NotifyOccupancyChanged();
	}
}

void AShooterControlPoint::NotifyOccupancyChanged()
{
	if (AShooterGameMode* GameMode = GetWorld()->GetAuthGameMode<AShooterGameMode>())
	{
		GameMode->NotifyControlPointOccupancyChanged(this);
	}
}

void AShooterControlPoint::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APlayerCharacter* Character = Cast<APlayerCharacter>(OtherActor);
	if (Character != nullptr && OtherComponent == Character->GetCapsuleComponent())
	{
		TrackCharacter(Character);
		NotifyOccupancyChanged();
	}
}

void AShooterControlPoint::HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex)
{
	APlayerCharacter* Character = Cast<APlayerCharacter>(OtherActor);
	if (Character != nullptr && OtherComponent == Character->GetCapsuleComponent())
	{
		RemoveCharacter(Character);
	}
}

void AShooterControlPoint::HandleCharacterEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
	RemoveCharacter(Cast<APlayerCharacter>(Actor));
}
