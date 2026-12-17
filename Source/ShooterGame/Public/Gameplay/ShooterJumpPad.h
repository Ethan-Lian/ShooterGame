#pragma once

#include "GameFramework/Actor.h"
#include "ShooterJumpPad.generated.h"

class APlayerCharacter;
class UArrowComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;

UCLASS()
class SHOOTERGAME_API AShooterJumpPad : public AActor
{
	GENERATED_BODY()

public:
	AShooterJumpPad();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad")
	TObjectPtr<USceneComponent> PadRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad")
	TObjectPtr<UStaticMeshComponent> RingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad")
	TObjectPtr<UStaticMeshComponent> ButtonMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad")
	TObjectPtr<UBoxComponent> ActivationVolume;

	UPROPERTY(VisibleAnywhere, Category = "Shooter|JumpPad")
	TObjectPtr<UArrowComponent> LaunchDirection;

	// Pad-local velocity in cm/s. Actor rotation aims the launch; actor scale does not change its strength.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad")
	FVector LaunchVelocity = FVector(1000.f, 0.f, 1300.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlightAirControl = 0.35f;

	// Per Pawn; one player's launch never locks another player out.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shooter|JumpPad", meta = (ClampMin = "0.1", Units = "s"))
	float RetriggerDelay = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shooter|JumpPad|Feedback")
	TObjectPtr<USoundBase> LaunchSound;

	UPROPERTY(EditDefaultsOnly, Category = "Shooter|JumpPad|Feedback", meta = (ClampMin = "0.01", Units = "s"))
	float FeedbackDuration = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "Shooter|JumpPad|Feedback", meta = (ClampMin = "0.0", Units = "cm"))
	float PressDepth = 8.f;

private:
	bool CanLaunchCharacter(const APlayerCharacter* Character) const;

	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayLaunchFeedback();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ButtonMaterial;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> LaunchAttenuation;

	TMap<TWeakObjectPtr<APlayerCharacter>, double> NextLaunchTimes;
	FVector ButtonRestLocation = FVector::ZeroVector;
	float FeedbackElapsed = 0.f;
};
