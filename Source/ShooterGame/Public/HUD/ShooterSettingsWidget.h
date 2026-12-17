#pragma once

#include "Blueprint/UserWidget.h"
#include "ShooterSettingsWidget.generated.h"

class UBorder;
class UButton;
class USlider;
class UTextBlock;

UCLASS()
class SHOOTERGAME_API UShooterSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UShooterSettingsWidget(const FObjectInitializer& ObjectInitializer);
	void ShowMenu();
	void HideMenu();
	bool IsQuitPending() const { return bQuitPending; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void RefreshSensitivityText();

	UFUNCTION()
	void HandleSensitivityChanged(float Value);

	UFUNCTION()
	void SaveSensitivity();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> MenuRoot;

	UPROPERTY(Transient)
	TObjectPtr<USlider> SensitivitySlider;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SensitivityText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ShortcutHint;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	float HintTimeRemaining = 8.f;
	bool bQuitPending = false;
};
