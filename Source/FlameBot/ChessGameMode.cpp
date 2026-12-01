#include "ChessGameMode.h"

#include "ChessBoardActor.h"
#include "ChessVRPawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

AChessGameMode::AChessGameMode()
{
	DefaultPawnClass = AChessVRPawn::StaticClass();
}

void AChessGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= 2)
	{
		ErrorMessage = TEXT("Oyun dolu");
	}
}

void AChessGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (NewPlayer && !NewPlayer->IsLocalController())
	{
		NotifyBoard(true); // rakip geldi
	}
}

void AChessGameMode::Logout(AController* Exiting)
{
	const APlayerController* PC = Cast<APlayerController>(Exiting);
	if (PC && !PC->IsLocalController())
	{
		NotifyBoard(false); // rakip ayrildi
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
