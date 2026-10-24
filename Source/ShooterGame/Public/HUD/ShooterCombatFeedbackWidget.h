#pragma once

#include "Blueprint/UserWidget.h"
#include "ShooterCombatFeedbackWidget.generated.h"

class UShooterHealthComponent;
class USoundBase;

UCLASS()
class SHOOTERGAME_API UShooterCombatFeedbackWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeFromHealthComponent(UShooterHealthComponent* InHealthComponent);
	void ClearHealthBinding();
	void SetFeedbackSounds(USoundBase* InHitConfirmSound, USoundBase* InDamageTakenSound);
	void NotifyConfirmedHit();
	void NotifyConfirmedKill(const FString& VictimName);
	void ResetFeedback();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FKillNotification
	{
		FText Text;
		float Remaining = 0.f;
	};

	TArray<FKillNotification> KillNotifications;

	UFUNCTION()
	void HandleHealthChanged(float OldValue, float NewValue);

	TWeakObjectPtr<UShooterHealthComponent> ObservedHealthComponent;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> HitConfirmSound;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> DamageTakenSound;

	float HitFeedbackRemaining = 0.f;
	float DamageFeedbackRemaining = 0.f;
	float DamageFeedbackStrength = 0.f;
	float DamageSoundCooldown = 0.f;
};
