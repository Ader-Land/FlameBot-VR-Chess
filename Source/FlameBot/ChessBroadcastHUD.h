#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ChessBroadcastHUD.generated.h"

class AChessBoardActor;
class SChessBroadcastOverlay;

/**
 * Yayin (hakem) ekrani: sadece "-Broadcast" ile acilan PC hostunda. Arayuz SChessBroadcastOverlay'dir;
 * burada katman eklenir ve kamera, tahta sag sutunun disinda kalacak sekilde kadrajlanir. H gizler, M hakem menusu.
 */
UCLASS()
class FLAMEBOT_API AChessBroadcastHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** H tusu ile acilir / kapanir. */
	bool bShowPanel = true;

	/** M tusu: hakem menusu (isimler, tuslar, skor sifirlama). */
	void ToggleRefereeMenu();

private:
	void FrameBoard();

	TWeakObjectPtr<AChessBoardActor> CachedBoard;
	TSharedPtr<SChessBroadcastOverlay> Overlay;
};
