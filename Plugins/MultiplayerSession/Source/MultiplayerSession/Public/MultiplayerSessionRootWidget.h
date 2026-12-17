#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "MultiplayerSessionRootWidget.generated.h"

class UCanvasPanel;
class UWidget;
class UBorder;
class UTextBlock;

UCLASS()
class MULTIPLAYERSESSION_API UMultiplayerSessionRootWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void AddWidgetToLayer(UWidget* Widget, int32 ZOrder);
	void RemoveWidgetFromLayer(UWidget* Widget);
	void ShowStatusMessage(const FText& Message);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;

private:
	void BuildRootWidgetTree();
	void HideStatusMessage();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY(Transient)
	TObjectPtr<UBorder> StatusPanel;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;
	FTimerHandle StatusTimer;
};
