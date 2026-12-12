#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MultiplayerSessionFlowSubsystem.h"
#include "Menu.generated.h"

class UButton;
class UTextBlock;
class UMultiplayerSessionUIManagerSubsystem;

UCLASS()
class MULTIPLAYERSESSION_API UMenu : public UUserWidget
{
	GENERATED_BODY()
	
public:
	// MenuLevel calls this signature. Travel destinations come only from project settings.
	UFUNCTION(BlueprintCallable)
	void MenuSetup(int32 NumberOfPublicConnections = 0, FString TypeOfMatch = FString(TEXT("FreeForAll")), FString Path = FString());
	
	virtual bool Initialize() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMultiplayerSessionFlowSubsystem> SessionFlow;
	
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> HostButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> HostButtonLabel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> RetryButton;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	int32 NumPublicConnections{0};

	UPROPERTY(BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FString MatchType{TEXT("FreeForAll")};
	
	bool bIsTearingDown = false;
	
	UFUNCTION()
	void JoinButtonClicked();
	UFUNCTION()
	void RetryButtonClicked();
	UFUNCTION()
	void QuitButtonClicked();

	void MenuTearDown();
	UMultiplayerSessionUIManagerSubsystem* GetUIManagerSubsystem() const;

	UFUNCTION()
	void HandleFlowStateChanged(EMultiplayerSessionFlowState State, FText Error);
};
