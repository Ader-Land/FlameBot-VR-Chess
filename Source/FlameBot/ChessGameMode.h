#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ChessGameMode.generated.h"

/**
 * Tek oyunculuda bota karsi oyun; ag oyununda (listen server) en fazla iki oyuncu.
 * Ikinci oyuncu gelince / gidince tahtaya bildirilir.
 */
UCLASS()
class FLAMEBOT_API AChessGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AChessGameMode();

	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

private:
	void NotifyBoard(bool bOpponentPresent);
};
