#include "ChessGameMode.h"

#include "ChessBoardActor.h"
#include "ChessBroadcastHUD.h"
#include "ChessNetSubsystem.h"
#include "ChessVRPawn.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

AChessGameMode::AChessGameMode()
{
	DefaultPawnClass = AChessVRPawn::StaticClass();
	HUDClass = AChessBroadcastHUD::StaticClass(); // yalnizca yayin hostunda cizer
}

bool AChessGameMode::IsBroadcastMode() const
{
	const UGameInstance* GI = GetGameInstance();
	const UChessNetSubsystem* Net = GI ? GI->GetSubsystem<UChessNetSubsystem>() : nullptr;
	return Net && Net->IsBroadcastHost();
}

void AChessGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	// Yayin modunda hostun yerel oyuncusu da sayilir: host + iki gozluk = 3.
	const int32 MaxControllers = IsBroadcastMode() ? 3 : 2;
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= MaxControllers)
	{
		ErrorMessage = TEXT("Oyun dolu");
	}
}

void AChessGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (NewPlayer && !NewPlayer->IsLocalController())
	{
		if (IsBroadcastMode())
		{
			// Ilk baglanan Beyaz, ikinci Siyah; ayrilan oyuncunun koltugu bos kalir ve yeni gelene verilir.
			if (AChessVRPawn* Pawn = Cast<AChessVRPawn>(NewPlayer->GetPawn()))
			{
				const uint8 Taken = ComputeSeatMask(NewPlayer);
				Pawn->SetSeat((Taken & 1) ? 2 : 1);
			}
			NotifySeats(nullptr);
		}
		else
		{
			NotifyBoard(true); // rakip geldi
		}
	}
}

void AChessGameMode::Logout(AController* Exiting)
{
	const APlayerController* PC = Cast<APlayerController>(Exiting);
	if (PC && !PC->IsLocalController())
	{
		if (IsBroadcastMode())
		{
			NotifySeats(Exiting); // cikan oyuncunun koltugu bosalir
		}
		else
		{
			NotifyBoard(false); // rakip ayrildi
		}
	}
	Super::Logout(Exiting);
}

void AChessGameMode::NotifyBoard(bool bOpponentPresent)
{
	if (AChessBoardActor* Board = Cast<AChessBoardActor>(UGameplayStatics::GetActorOfClass(this, AChessBoardActor::StaticClass())))
	{
		Board->SetOpponentPresent(bOpponentPresent);
	}
}

uint8 AChessGameMode::ComputeSeatMask(const AController* Exclude) const
{
	uint8 Mask = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC || PC == Exclude || PC->IsLocalController()) continue;
		const AChessVRPawn* Pawn = Cast<AChessVRPawn>(PC->GetPawn());
		if (!Pawn) continue;
		if (Pawn->GetSeat() == 1) Mask |= 1;
		else if (Pawn->GetSeat() == 2) Mask |= 2;
	}
	return Mask;
}

void AChessGameMode::NotifySeats(const AController* Exclude)
{
	if (AChessBoardActor* Board = Cast<AChessBoardActor>(UGameplayStatics::GetActorOfClass(this, AChessBoardActor::StaticClass())))
	{
		Board->SetSeatMask(ComputeSeatMask(Exclude));
	}
}
