#include "Gameplay/ShooterJumpPad.h"

#include "Character/PlayerCharacter.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/ShooterMovementStateComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameState/ShooterGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PlayerState/ShooterPlayerState.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace ShooterJumpPad
{
	const FName EmissiveParameter(TEXT("EmissiveStrength_Final"));
	constexpr float IdleGlow = 0.5f;
	constexpr float LaunchGlow = 5.f;
}

AShooterJumpPad::AShooterJumpPad()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	SetReplicateMovement(false);

	PadRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PadRoot"));
	SetRootComponent(PadRoot);

	RingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RingMesh"));
	RingMesh->SetupAttachment(PadRoot);
	RingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ButtonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ButtonMesh"));
	ButtonMesh->SetupAttachment(PadRoot);
	ButtonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RingAsset(
		TEXT("/Game/LearningKit_Games/Assets/Props/Buttons/Button_A/SM_Button_A_Ring.SM_Button_A_Ring"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ButtonAsset(
		TEXT("/Game/LearningKit_Games/Assets/Props/Buttons/Button_A/SM_Button_A_Push.SM_Button_A_Push"));
	RingMesh->SetStaticMesh(RingAsset.Object);
	ButtonMesh->SetStaticMesh(ButtonAsset.Object);

	ActivationVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("ActivationVolume"));
	ActivationVolume->SetupAttachment(PadRoot);
	ActivationVolume->InitBoxExtent(FVector(50.f, 50.f, 35.f));
	ActivationVolume->SetRelativeLocation(FVector(0.f, 0.f, 35.f));
	// JumpPad object channel; excluded from the weapon's WorldStatic/WorldDynamic/Pawn queries.
	ActivationVolume->SetCollisionObjectType(ECC_GameTraceChannel2);
	ActivationVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ActivationVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	ActivationVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ActivationVolume->SetGenerateOverlapEvents(true);
	ActivationVolume->SetCanEverAffectNavigation(false);

	LaunchDirection = CreateDefaultSubobject<UArrowComponent>(TEXT("LaunchDirection"));
	LaunchDirection->SetupAttachment(PadRoot);
	LaunchDirection->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	LaunchDirection->ArrowColor = FColor(255, 210, 60);
	LaunchDirection->SetHiddenInGame(true);

	static ConstructorHelpers::FObjectFinder<USoundBase> SoundAsset(
		TEXT("/Game/LearningKit_Games/Assets/SFX/SFX_Wind_Short.SFX_Wind_Short"));
	LaunchSound = SoundAsset.Object;
	LaunchAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("LaunchAttenuation"));
	LaunchAttenuation->Attenuation.AttenuationShapeExtents = FVector(250.f);
	LaunchAttenuation->Attenuation.FalloffDistance = 1800.f;
}

void AShooterJumpPad::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	LaunchDirection->SetRelativeRotation(LaunchVelocity.Rotation());
}

void AShooterJumpPad::BeginPlay()
{
	Super::BeginPlay();
	ButtonRestLocation = ButtonMesh->GetRelativeLocation();
	if (GetNetMode() != NM_DedicatedServer)
	{
		ButtonMaterial = ButtonMesh->CreateDynamicMaterialInstance(0);
		if (ButtonMaterial != nullptr)
		{
			ButtonMaterial->SetScalarParameterValue(ShooterJumpPad::EmissiveParameter, ShooterJumpPad::IdleGlow);
		}
	}
	if (HasAuthority())
	{
		ActivationVolume->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	}
}

void AShooterJumpPad::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActivationVolume->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
	NextLaunchTimes.Reset();
	Super::EndPlay(EndPlayReason);
}

bool AShooterJumpPad::CanLaunchCharacter(const APlayerCharacter* Character) const
{
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	if (Character == nullptr || State == nullptr || !State->IsMatchGameplayAllowed())
	{
		return false;
	}

	const AShooterPlayerState* PlayerState = Character->GetPlayerState<AShooterPlayerState>();
	const UShooterPawnExtensionComponent* Extension = Character->GetPawnExtensionComponent();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	return PlayerState != nullptr && PlayerState->GetPawn() == Character
		&& Character->GetController() != nullptr && Extension->IsGameplayReady()
		&& !Character->IsDead() && Movement->IsActive() && Movement->MovementMode != MOVE_None;
}

void AShooterJumpPad::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APlayerCharacter* Character = Cast<APlayerCharacter>(OtherActor);
	if (!CanLaunchCharacter(Character) || OtherComponent != Character->GetCapsuleComponent())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = NextLaunchTimes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Value() <= Now)
		{
			It.RemoveCurrent();
		}
	}
	if (NextLaunchTimes.Contains(Character))
	{
		return;
	}

	// Reserve this launch before LaunchCharacter can synchronously invoke OnLaunched.
	NextLaunchTimes.Add(Character, Now + RetriggerDelay);
	MulticastPlayLaunchFeedback();
	Character->GetMovementStateComponent()->LaunchFromJumpPad(
		GetActorRotation().RotateVector(LaunchVelocity), FlightAirControl);
}

void AShooterJumpPad::MulticastPlayLaunchFeedback_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	FeedbackElapsed = 0.f;
	SetActorTickEnabled(true);
	ButtonMesh->SetRelativeLocation(ButtonRestLocation - FVector(0.f, 0.f, PressDepth));
	if (ButtonMaterial != nullptr)
	{
		ButtonMaterial->SetScalarParameterValue(ShooterJumpPad::EmissiveParameter, ShooterJumpPad::LaunchGlow);
	}
	if (LaunchSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, GetActorLocation(), 0.5f, 1.4f, 0.f, LaunchAttenuation);
	}
}

void AShooterJumpPad::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FeedbackElapsed += DeltaSeconds;
	const float Pulse = 1.f - FMath::Clamp(FeedbackElapsed / FeedbackDuration, 0.f, 1.f);
	ButtonMesh->SetRelativeLocation(ButtonRestLocation - FVector(0.f, 0.f, PressDepth * Pulse));
	if (ButtonMaterial != nullptr)
	{
		ButtonMaterial->SetScalarParameterValue(ShooterJumpPad::EmissiveParameter,
			FMath::Lerp(ShooterJumpPad::IdleGlow, ShooterJumpPad::LaunchGlow, Pulse));
	}
	if (Pulse <= 0.f)
	{
		SetActorTickEnabled(false);
	}
}
