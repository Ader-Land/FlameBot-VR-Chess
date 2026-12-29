#include "ChessBroadcastHUD.h"

#include "ChessBoardActor.h"
#include "ChessVRPawn.h"
#include "SChessBroadcastOverlay.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"

void AChessBroadcastHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!CachedBoard.IsValid())
	{
		CachedBoard = Cast<AChessBoardActor>(UGameplayStatics::GetActorOfClass(this, AChessBoardActor::StaticClass()));
	}
	AChessBoardActor* Board = CachedBoard.Get();
	if (!Canvas || !Board || !Board->IsSpectatorHost() || !GEngine || !GEngine->GameViewport) return;

	if (!Overlay.IsValid())
	{
		SAssignNew(Overlay, SChessBroadcastOverlay).Board(CachedBoard);
		GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 10);
	}
	Overlay->SetVisibility(bShowPanel ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	FrameBoard();
}

void AChessBroadcastHUD::FrameBoard()
{
	APlayerController* PC = GetOwningPlayerController();
	AChessVRPawn* Pawn = PC ? Cast<AChessVRPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn || Pawn->IsPanelView() || Canvas->SizeY < 1.f) return;

	// Tahta + yenen tas tepsileri: X -450..650, Y -470..470 (cm). Ustten bakista ekranin yukarisi +X.
	const float Scale = Canvas->SizeY / 1080.f;
	const float DesignW = Canvas->SizeX / Scale;
	const float Column = SChessBroadcastOverlay::ColumnWidth(DesignW);
	const float Region = DesignW - Column;
	const float Target = FMath::Min((Region - 48.f) / 940.f, (1080.f - 32.f) / 1100.f) * Scale; // piksel / cm

	FVector2D A, B;
	if (!PC->ProjectWorldLocationToScreen(FVector(100.f, 0.f, 0.f), A) ||
		!PC->ProjectWorldLocationToScreen(FVector(100.f, 400.f, 0.f), B)) return;
	const float Current = FVector2D::Distance(A, B) / 400.f;
	if (Current <= KINDA_SMALL_NUMBER) return;

	const float Height = Pawn->BroadcastCameraHeight * Current / Target;
	const float Right = (Column * 0.5f * Scale) / Target; // tahtayi sol alanin ortasina al
	if (!FMath::IsNearlyEqual(Height, Pawn->BroadcastCameraHeight, 2.f) || !FMath::IsNearlyEqual(Right, Pawn->BroadcastCameraOffset.Y, 2.f))
	{
		Pawn->SetBroadcastFraming(FVector(100.f, Right, Height));
	}
}

void AChessBroadcastHUD::ToggleRefereeMenu()
{
	if (!Overlay.IsValid()) return;
	bShowPanel = true;
	Overlay->SetVisibility(EVisibility::SelfHitTestInvisible);
	Overlay->SetMenuOpen(!Overlay->IsMenuOpen());
}

void AChessBroadcastHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Overlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::EndPlay(EndPlayReason);
}
