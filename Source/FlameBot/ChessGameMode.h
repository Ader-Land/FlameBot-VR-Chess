#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ChessGameMode.generated.h"

/**
 * Tek oyunculuda bota karsi oyun; ag oyununda (listen server) en fazla iki oyuncu.
 * Ikinci oyuncu gelince / gidince tahtaya bildirilir.
 *
 * Yayin modu (PC "-Broadcast"): host oynamaz; en fazla iki uzak oyuncu baglanir. Ilk baglanan Beyaz, ikinci Siyah
 * koltugunu alir (pawn'in Seat'i); koltuk dolulugu tahtaya SeatMask olarak bildirilir.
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

	bool IsBroadcastMode() const;

	/** Uzak oyuncularin koltuk dolulugu (bit0 Beyaz, bit1 Siyah); Exclude cikan oyuncudur. */
	uint8 ComputeSeatMask(const AController* Exclude) const;
	void NotifySeats(const AController* Exclude);
};
