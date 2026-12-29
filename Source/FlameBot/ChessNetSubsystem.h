#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "ChessNetSubsystem.generated.h"

class FOnlineSessionSearch;
class UNetDriver;

/** Ayni agda bulunan bir oyun. */
USTRUCT(BlueprintType)
struct FChessFoundGame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Chess|Net")
	FString Name;

	/** ClientTravel icin "ip:port". */
	UPROPERTY(BlueprintReadOnly, Category="Chess|Net")
	FString Address;
};

DECLARE_MULTICAST_DELEGATE(FOnChessNetChanged);

/**
 * Ayni agda (LAN) insana karsi oyun: oyun kurma (listen server), LAN aramasi (OnlineSubsystem Null),
 * IP ile baglanma ve bota donus. GameInstance ile yasar: harita degisse de durum korunur.
 */
UCLASS()
class FLAMEBOT_API UChessNetSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 GamePort = 7777;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Oyunu kur: LAN oturumu ilan edilir ve harita "listen" ile yeniden acilir. */
	void HostGame(bool bHostPlaysWhite);

	/** Ayni agdaki oyunlari ara (sonuc OnNetChanged ile bildirilir). */
	void FindGames();

	/** Bulunan oyunlardan birine baglan. */
	void JoinFound(int32 Index);

	/** IP ile baglan ("192.168.1.5" ya da "192.168.1.5:7777"). */
	void JoinAddress(const FString& Address);

	/** Ag oyunundan cik: tek oyunculu haritaya don (kayitli bot oyunu devam eder). */
	void Leave();

	/** Ag oyunundan cikip verilen renkle yeni bot oyunu baslat. */
	void LeaveToBot(bool bPlayerWhite);

	bool GetHostPlaysWhite() const { return bHostWhite; }

	/** PC "-Broadcast" ile acildi: host oynamaz, iki gozluk istemci olarak baglanir (hakem / yayin ekrani). */
	bool IsBroadcastHost() const { return bBroadcastHost; }
	bool IsSearching() const { return bSearching; }
	const TArray<FChessFoundGame>& GetFoundGames() const { return Found; }
	const FString& GetStatusText() const { return StatusText; }

	/** Bu cihazin yerel ag adresi (IPv4). */
	FString GetLocalIp();

	/** Baglanti koptuysa (rakip ayrildi vb.) gosterilecek mesaji bir kez verir. */
	bool ConsumeDisconnectMessage(FString& OutMessage);

	/** Arama / durum degisince yayinlanir. */
	FOnChessNetChanged OnNetChanged;

private:
	void OpenListenMap();
	void OpenStandaloneMap();
	void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void OnFindSessionsComplete(bool bWasSuccessful);
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
	void DestroySessionIfAny();

	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FChessFoundGame> Found;
	FString StatusText;
	FString CachedLocalIp;
	FString DisconnectMessage;
	bool bHostWhite = true;
	bool bBroadcastHost = false;
	bool bSearching = false;
	bool bPendingHost = false;

	FDelegateHandle CreateHandle;
	FDelegateHandle DestroyHandle;
	FDelegateHandle FindHandle;
	FDelegateHandle NetFailureHandle;
	FDelegateHandle TravelFailureHandle;
};
