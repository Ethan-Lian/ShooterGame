#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/ShooterControlPointTypes.h"
#include "ShooterControlPoint.generated.h"

class APlayerCharacter;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UTextRenderComponent;

// Place exactly one in the gameplay map. Only the server tracks occupancy.
UCLASS()
class SHOOTERGAME_API AShooterControlPoint : public AActor
{
	GENERATED_BODY()

public:
	AShooterControlPoint();
	virtual void Tick(float DeltaSeconds) override;

	// classify the currently overlapping, living players.
	FShooterControlPointState EvaluateOccupancy() const;

	// Geometry candidates only: Capsule overlaps, not a list of living players.
	void GetOverlappingCharacters(TArray<APlayerCharacter*>& OutCharacters) const;

	// Death/Logout can remove a candidate before its Pawn is destroyed.
	void RemoveCharacter(APlayerCharacter* Character);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|ControlPoint")
	TObjectPtr<UBoxComponent> CaptureVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|ControlPoint|Presentation")
	TObjectPtr<UStaticMeshComponent> PlatformMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shooter|ControlPoint|Presentation")
	TObjectPtr<USoundBase> StateChangeSound;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|ControlPoint|Presentation")
	TObjectPtr<USceneComponent> ObjectiveMarkerRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|ControlPoint|Presentation")
	TObjectPtr<UTextRenderComponent> ObjectiveLetter;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|ControlPoint|Presentation")
	TObjectPtr<UTextRenderComponent> ObjectiveStatus;

private:
	void TrackCharacter(APlayerCharacter* Character);
	void NotifyOccupancyChanged();
	void UpdatePresentation(float DeltaSeconds);
	void ApplyPresentation(const FShooterControlPointState& State, AShooterPlayerState* LocalPlayerState);
	void UpdatePresentationMaterials(float WorldTimeSeconds) const;
	void UpdateObjectiveMarkerView() const;
	AShooterPlayerState* GetLocalPlayerState() const;

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex);

	UFUNCTION()
	void HandleCharacterEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	TSet<TWeakObjectPtr<APlayerCharacter>> OverlappingCharacters;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlatformMaterial;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> StateChangeAttenuation;

	TWeakObjectPtr<AShooterPlayerState> LastObservedSolePlayer;
	TWeakObjectPtr<AShooterPlayerState> LastPresentedSolePlayer;
	TWeakObjectPtr<AShooterPlayerState> LastPresentedLocalPlayer;
	EShooterControlPointStatus LastObservedStatus = EShooterControlPointStatus::Empty;
	EShooterControlPointStatus PresentedStatus = EShooterControlPointStatus::Empty;
	FLinearColor PresentationColor = FLinearColor::White;
	float PresentationTimeSeconds = 0.f;
	bool bHasObservedControlPointState = false;
	bool bHasResolvedObservedSolePlayer = false;
	bool bHasAppliedPresentation = false;
};
