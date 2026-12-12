#include "Menu.h"
#include "MultiplayerSessionUIManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "MultiplayerMenu"

void UMenu::MenuSetup(int32 NumberOfPublicConnections, FString TypeOfMatch, FString Path)
{
	bIsTearingDown = false;
	HostButtonLabel->SetText(LOCTEXT("JoinServer", "连接专服"));
	NumPublicConnections = NumberOfPublicConnections;
	MatchType = TypeOfMatch;
	
	if (UMultiplayerSessionUIManagerSubsystem* UIManagerSubsystem = GetUIManagerSubsystem())
	{
		UIManagerSubsystem->ShowMenu(this);
	}

	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance)
	{
		SessionFlow = GameInstance->GetSubsystem<UMultiplayerSessionFlowSubsystem>();
	}
	
	if (SessionFlow)
	{
		SessionFlow->OnStateChanged.AddUniqueDynamic(this, &ThisClass::HandleFlowStateChanged);
		HandleFlowStateChanged(SessionFlow->GetState(), SessionFlow->GetLastError());
	}
}

void UMenu::MenuTearDown()
{
	if (bIsTearingDown)
	{
		return;
	}

	bIsTearingDown = true;

	if (SessionFlow)
	{
		SessionFlow->OnStateChanged.RemoveDynamic(this, &ThisClass::HandleFlowStateChanged);
	}

	if (UMultiplayerSessionUIManagerSubsystem* UIManagerSubsystem = GetUIManagerSubsystem())
	{
		UIManagerSubsystem->HideMenu(this);
	}
}

bool UMenu::Initialize()
{
	const bool bSuccess = Super::Initialize();
	if (!bSuccess)
	{
		return false;
	}

	if (HostButton)
	{
		HostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::JoinButtonClicked);
		SetDesiredFocusWidget(HostButton);
	}
	if (RetryButton)
	{
		RetryButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RetryButtonClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::QuitButtonClicked);
	}

	return true;
}

void UMenu::NativeDestruct()
{
	MenuTearDown();
	Super::NativeDestruct();
}

void UMenu::JoinButtonClicked()
{
	if (SessionFlow)
	{
		SessionFlow->JoinGame(NumPublicConnections, MatchType);
	}
}

void UMenu::HandleFlowStateChanged(EMultiplayerSessionFlowState State, FText Error)
{
	if (HostButton)
	{
		HostButton->SetIsEnabled(State == EMultiplayerSessionFlowState::Idle && !SessionFlow->IsBusy());
	}
	if (StatusText)
	{
		FText Message;
		switch (State)
		{
		case EMultiplayerSessionFlowState::Idle:
			Message = FText::GetEmpty();
			break;
		case EMultiplayerSessionFlowState::CreatingSession:
			Message = LOCTEXT("Creating", "正在创建 Steam 邀请会话…");
			break;
		case EMultiplayerSessionFlowState::JoiningSession:
			Message = LOCTEXT("Joining", "正在加入好友的 Steam 会话…");
			break;
		case EMultiplayerSessionFlowState::Traveling:
			Message = LOCTEXT("Traveling", "正在加载，请稍候…");
			break;
		case EMultiplayerSessionFlowState::Leaving:
			Message = LOCTEXT("Leaving", "正在离开房间…");
			break;
		default:
			Message = LOCTEXT("Busy", "正在处理房间操作…");
			break;
		}
		StatusText->SetText(Error.IsEmpty() ? Message : Error);
	}
	if (RetryButton)
	{
		RetryButton->SetVisibility(State == EMultiplayerSessionFlowState::CleanupFailed
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UMenu::RetryButtonClicked()
{
	SessionFlow->LeaveSession();
}

void UMenu::QuitButtonClicked()
{
	if (SessionFlow)
	{
		SessionFlow->QuitToDesktop();
	}
}

UMultiplayerSessionUIManagerSubsystem* UMenu::GetUIManagerSubsystem() const
{
	UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UMultiplayerSessionUIManagerSubsystem>() : nullptr;
}

#undef LOCTEXT_NAMESPACE
