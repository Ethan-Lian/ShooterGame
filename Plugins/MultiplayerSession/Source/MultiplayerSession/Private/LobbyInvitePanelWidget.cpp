#include "LobbyInvitePanelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "LobbyInvitePanel"

void ULobbyInvitePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Flow = GetGameInstance()->GetSubsystem<UMultiplayerSessionFlowSubsystem>();
	SetIsFocusable(true);
	SetDesiredFocusWidget(InviteButton);
	InviteButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleInviteClicked);
	if (StartButton)
	{
		StartButton->SetVisibility(ESlateVisibility::Collapsed);
	}
	LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked);
	Flow->OnStateChanged.AddUniqueDynamic(this, &ThisClass::HandleFlowStateChanged);
	RefreshMembers();
	HandleFlowStateChanged(Flow->GetState(), Flow->GetLastError());
	// GameState exposes no member-list changed delegate. Poll this small lobby snapshot,
	// rebuilding rows only when membership, replicated names, or local ownership change.
	GetWorld()->GetTimerManager().SetTimer(MemberRefreshTimer, this, &ThisClass::RefreshMembers, 0.5f, true);
}

void ULobbyInvitePanelWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MemberRefreshTimer);
	}
	InviteButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleInviteClicked);
	LeaveButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleLeaveClicked);
	Flow->OnStateChanged.RemoveDynamic(this, &ThisClass::HandleFlowStateChanged);
	CachedMembers.Reset();
	CachedMemberNames.Reset();
	CachedLocalPlayer.Reset();
	CachedCapacity = -1;
	Super::NativeDestruct();
}

void ULobbyInvitePanelWidget::HandleInviteClicked()
{
	if (!Flow->InviteFriends())
	{
		StatusText->SetText(LOCTEXT("InviteUnavailable", "无法打开 Steam 邀请面板，请确认 Steam 与游戏内覆盖已启用。"));
	}
}

void ULobbyInvitePanelWidget::HandleLeaveClicked()
{
	Flow->LeaveSession();
}

void ULobbyInvitePanelWidget::RefreshMembers()
{
	TArray<TWeakObjectPtr<APlayerState>> Members;
	TArray<FString> MemberNames;
	if (const AGameStateBase* GameState = GetWorld()->GetGameState())
	{
		for (APlayerState* Player : GameState->PlayerArray)
		{
			if (IsValid(Player) && !Player->IsInactive())
			{
				Members.Add(Player);
				MemberNames.Add(Player->GetPlayerName());
			}
		}
	}
	const APlayerController* Controller = GetOwningPlayer();
	APlayerState* LocalPlayer = Controller ? Controller->GetPlayerState<APlayerState>() : nullptr;
	const int32 Capacity = Flow->GetSessionCapacity();
	if (Members == CachedMembers && MemberNames == CachedMemberNames
		&& LocalPlayer == CachedLocalPlayer.Get() && Capacity == CachedCapacity)
	{
		return;
	}
	CachedMembers = MoveTemp(Members);
	CachedMemberNames = MoveTemp(MemberNames);
	CachedLocalPlayer = LocalPlayer;
	CachedCapacity = Capacity;
	MemberList->ClearChildren();
	const int32 SeatCount = FMath::Max(CachedMembers.Num(), Capacity);
	for (int32 Index = 0; Index < SeatCount; ++Index)
	{
		AddMemberSeat(Index < CachedMembers.Num() ? CachedMembers[Index].Get() : nullptr);
	}
	UpdateActions();
}

void ULobbyInvitePanelWidget::AddMemberSeat(const APlayerState* Player)
{
	USizeBox* SeatSize = WidgetTree->ConstructWidget<USizeBox>();
	SeatSize->SetWidthOverride(220.f);
	SeatSize->SetHeightOverride(148.f);
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	SeatSize->SetContent(Content);
	USizeBox* PortraitSize = WidgetTree->ConstructWidget<USizeBox>();
	PortraitSize->SetWidthOverride(100.f);
	PortraitSize->SetHeightOverride(100.f);
	UImage* Portrait = WidgetTree->ConstructWidget<UImage>();
	Portrait->SetBrushFromTexture(Player ? MemberPortrait.Get() : EmptyPortrait.Get());
	PortraitSize->SetContent(Portrait);
	UVerticalBoxSlot* PortraitSlot = Content->AddChildToVerticalBox(PortraitSize);
	PortraitSlot->SetHorizontalAlignment(HAlign_Center);
	PortraitSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	const FString Name = Player ? Player->GetPlayerName() : FString();
	UTextBlock* NameText = WidgetTree->ConstructWidget<UTextBlock>();
	NameText->SetText(!Player ? LOCTEXT("EmptySeat", "等待加入")
		: Name.IsEmpty() ? LOCTEXT("ConnectingMember", "正在连接…") : FText::FromString(Name));
	NameText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18));
	NameText->SetColorAndOpacity(FSlateColor(Player
		? FLinearColor(0.94f, 0.98f, 1.f) : FLinearColor(0.45f, 0.56f, 0.62f)));
	NameText->SetJustification(ETextJustify::Center);
	NameText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Content->AddChildToVerticalBox(NameText);
	if (Player)
	{
		const bool bIsLocalPlayer = Player == CachedLocalPlayer.Get();
		UTextBlock* StateText = WidgetTree->ConstructWidget<UTextBlock>();
		StateText->SetText(bIsLocalPlayer ? LOCTEXT("LocalMember", "你") : LOCTEXT("MemberJoined", "已加入"));
		StateText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 15));
		StateText->SetColorAndOpacity(FSlateColor(bIsLocalPlayer
			? FLinearColor(0.12f, 0.88f, 0.82f) : FLinearColor(0.45f, 0.56f, 0.62f)));
		StateText->SetJustification(ETextJustify::Center);
		Content->AddChildToVerticalBox(StateText);
	}
	if (UHorizontalBoxSlot* MemberSlot = Cast<UHorizontalBoxSlot>(MemberList->AddChild(SeatSize)))
	{
		MemberSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		MemberSlot->SetHorizontalAlignment(HAlign_Center);
		MemberSlot->SetVerticalAlignment(VAlign_Center);
	}
}

void ULobbyInvitePanelWidget::HandleFlowStateChanged(EMultiplayerSessionFlowState State, FText Error)
{
	RoomStatusText->SetText(State == EMultiplayerSessionFlowState::Leaving
		? LOCTEXT("Leaving", "正在离开服务器…")
		: LOCTEXT("WaitingForPlayers", "已连接专服 · 等待玩家加入后自动开局"));
	StatusText->SetText(Error);
	UpdateActions();
}

void ULobbyInvitePanelWidget::UpdateActions()
{
	InviteButton->SetIsEnabled(Flow->CanInviteFriends());
	LeaveButton->SetIsEnabled(!Flow->IsBusy());
}

#undef LOCTEXT_NAMESPACE
