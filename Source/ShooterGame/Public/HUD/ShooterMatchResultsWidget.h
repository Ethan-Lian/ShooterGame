#pragma once

#include "Blueprint/UserWidget.h"
#include "Gameplay/ShooterMatchResultTypes.h"
#include "ShooterMatchResultsWidget.generated.h"

class UTextBlock;
class UVerticalBox;
class UShooterMatchResultRowWidget;

UCLASS(Abstract)
class SHOOTERGAME_API UShooterMatchResultsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UShooterMatchResultsWidget(const FObjectInitializer& ObjectInitializer);

	void ShowPendingResults();
	void ShowResults(const FShooterMatchResults& Results);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(EditDefaultsOnly, Category = "Shooter|Match")
	TSubclassOf<UShooterMatchResultRowWidget> ResultRowWidgetClass;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ResultsTitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ResultsSubtitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> ResultsRows;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ResultsStatusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> HostStatusText;

private:
	void RefreshNextMatchStatus();

	TArray<FShooterMatchResultRow> RenderedRows;
	int32 RenderedLocalPlayerId = INDEX_NONE;
	bool bHasRenderedResults = false;
};
