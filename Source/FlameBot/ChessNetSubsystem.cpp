#include "ChessNetSubsystem.h"

#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IPAddress.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "SocketSubsystem.h"

namespace
{
	const TCHAR* ChessMapPath = TEXT("/Game/Chess/Maps/ChessMap");
	const FName HostNameKey(TEXT("FB_HOST"));

	// AChessBoardActor ile ayni kayit bolumu (kaydet / devam et).
	constexpr const TCHAR* SavedSection = TEXT("FlameBotGame");
}

static IOnlineSessionPtr GetSessions(const UWorld* World)
{
	return World ? Online::GetSessionInterface(World) : nullptr;
}

void UChessNetSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Yayin (turnuva) modu: PC "-Broadcast" ile acilirsa kendiliginden host olur ve oynamaz.
	bBroadcastHost = FParse::Param(FCommandLine::Get(), TEXT("Broadcast"));
	if (GEngine)
	{
		NetFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UChessNetSubsystem::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UChessNetSubsystem::HandleTravelFailure);
	}
}

void UChessNetSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	if (IOnlineSessionPtr S = GetSessions(GetWorld()))
	{
		S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
		S->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}
	Super::Deinitialize();
}

FString UChessNetSubsystem::GetLocalIp()
{
	if (!CachedLocalIp.IsEmpty()) return CachedLocalIp;

	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return TEXT("?");

	TArray<TSharedPtr<FInternetAddr>> Addresses;
	if (SS->GetLocalAdapterAddresses(Addresses))
	{
		for (const TSharedPtr<FInternetAddr>& A : Addresses)
		{
			if (!A.IsValid() || A->GetProtocolType() != FNetworkProtocolTypes::IPv4) continue;
			const FString S = A->ToString(false);
			if (S.StartsWith(TEXT("127.")) || S.StartsWith(TEXT("169.254.")) || S == TEXT("0.0.0.0")) continue;
			CachedLocalIp = S;
			return CachedLocalIp;
		}
	}

	bool bCanBindAll = false;
	const TSharedRef<FInternetAddr> Local = SS->GetLocalHostAddr(*GLog, bCanBindAll);
	CachedLocalIp = Local->ToString(false);
	return CachedLocalIp;
}

bool UChessNetSubsystem::ConsumeDisconnectMessage(FString& OutMessage)
{
	if (DisconnectMessage.IsEmpty()) return false;
	OutMessage = DisconnectMessage;
	DisconnectMessage.Reset();
	return true;
}

// ---------------- Oyun kurma ----------------

void UChessNetSubsystem::HostGame(bool bHostPlaysWhite)
{
	bHostWhite = bHostPlaysWhite;
	UE_LOG(LogTemp, Log, TEXT("[ChessNet] Oyun kuruluyor (host %s)"), bHostWhite ? TEXT("Beyaz") : TEXT("Siyah"));
	StatusText = TEXT("Oyun kuruluyor...");
	OnNetChanged.Broadcast();

	IOnlineSessionPtr S = GetSessions(GetWorld());
	if (!S.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[ChessNet] Oturum arayuzu yok"));
		OpenListenMap(); // arama olmadan da IP ile katilinabilir
		return;
	}

	if (S->GetNamedSession(NAME_GameSession))
	{
		// Onceki oturumu kapat, sonra yeniden kur.
		bPendingHost = true;
		DestroySessionIfAny();
		return;
	}

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = true;
	Settings.NumPublicConnections = 2;
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bUsesPresence = false;
	Settings.bAllowJoinViaPresence = false;
	Settings.Set(HostNameKey, GetLocalIp(), EOnlineDataAdvertisementType::ViaOnlineService);

	S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	CreateHandle = S->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &UChessNetSubsystem::OnCreateSessionComplete));

	const bool bStarted = S->CreateSession(0, NAME_GameSession, Settings);
	UE_LOG(LogTemp, Log, TEXT("[ChessNet] CreateSession baslatildi: %d"), bStarted ? 1 : 0);
	if (!bStarted)
	{
		S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		OpenListenMap();
	}
}

void UChessNetSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr S = GetSessions(GetWorld()))
	{
		S->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	}
	UE_LOG(LogTemp, Log, TEXT("[ChessNet] LAN oturumu %s"), bWasSuccessful ? TEXT("kuruldu") : TEXT("kurulamadi (IP ile katilim yine calisir)"));
	OpenListenMap();
}

void UChessNetSubsystem::OpenListenMap()
{
	StatusText.Reset();
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(ChessMapPath), true, TEXT("listen"));
}

void UChessNetSubsystem::OpenStandaloneMap()
{
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(ChessMapPath), true);
}

void UChessNetSubsystem::DestroySessionIfAny()
{
	IOnlineSessionPtr S = GetSessions(GetWorld());
	if (!S.IsValid() || !S->GetNamedSession(NAME_GameSession))
	{
		if (bPendingHost)
		{
			bPendingHost = false;
			HostGame(bHostWhite);
		}
		return;
	}
	S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
	DestroyHandle = S->AddOnDestroySessionCompleteDelegate_Handle(
		FOnDestroySessionCompleteDelegate::CreateUObject(this, &UChessNetSubsystem::OnDestroySessionComplete));
	if (!S->DestroySession(NAME_GameSession))
	{
		OnDestroySessionComplete(NAME_GameSession, false);
	}
}

void UChessNetSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (IOnlineSessionPtr S = GetSessions(GetWorld()))
	{
		S->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
	}
	if (bPendingHost)
	{
		bPendingHost = false;
		HostGame(bHostWhite);
	}
}

// ---------------- Arama / katilma ----------------

void UChessNetSubsystem::FindGames()
{
	Found.Reset();
	IOnlineSessionPtr S = GetSessions(GetWorld());
	if (!S.IsValid())
	{
		bSearching = false;
		StatusText = TEXT("Arama yapılamıyor\nIP ile bağlanın");
		OnNetChanged.Broadcast();
		return;
	}
	if (bSearching) return;

	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = true;
	Search->MaxSearchResults = 10;

	S->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	FindHandle = S->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &UChessNetSubsystem::OnFindSessionsComplete));

	bSearching = true;
	StatusText = TEXT("Aynı ağda oyun aranıyor...");
	OnNetChanged.Broadcast();

	if (!S->FindSessions(0, Search.ToSharedRef()))
	{
		OnFindSessionsComplete(false);
	}
}

void UChessNetSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
	IOnlineSessionPtr S = GetSessions(GetWorld());
	if (S.IsValid())
	{
		S->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}
	bSearching = false;
	Found.Reset();

	if (S.IsValid() && Search.IsValid())
	{
		for (const FOnlineSessionSearchResult& R : Search->SearchResults)
		{
			FString Address;
			if (!S->GetResolvedConnectString(R, NAME_GamePort, Address) || Address.IsEmpty()) continue;
			if (Found.ContainsByPredicate([&Address](const FChessFoundGame& G) { return G.Address == Address; })) continue; // ayni oyun birden fazla ag kartindan yanit verebilir
			FChessFoundGame G;
			FString HostName;
			R.Session.SessionSettings.Get(HostNameKey, HostName);
			G.Name = HostName.IsEmpty() ? Address : HostName;
			G.Address = Address;
			Found.Add(G);
		}
	}

	StatusText = Found.Num() > 0
		? FString::Printf(TEXT("%d oyun bulundu"), Found.Num())
		: FString(TEXT("Oyun bulunamadı\nIP ile deneyin"));
	OnNetChanged.Broadcast();
}

void UChessNetSubsystem::JoinFound(int32 Index)
{
	if (Found.IsValidIndex(Index)) JoinAddress(Found[Index].Address);
}

void UChessNetSubsystem::JoinAddress(const FString& InAddress)
{
	FString Address = InAddress.TrimStartAndEnd();
	if (Address.IsEmpty()) return;
	if (!Address.Contains(TEXT(":"))) Address += FString::Printf(TEXT(":%d"), GamePort);

	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!PC) return;

	StatusText = FString::Printf(TEXT("Bağlanılıyor...\n%s"), *Address);
	OnNetChanged.Broadcast();
	UE_LOG(LogTemp, Log, TEXT("[ChessNet] Baglaniliyor: %s"), *Address);
	PC->ClientTravel(Address, TRAVEL_Absolute);
}

void UChessNetSubsystem::Leave()
{
	DestroySessionIfAny();
	OpenStandaloneMap();
}

void UChessNetSubsystem::LeaveToBot(bool bPlayerWhite)
{
	// Bos bir bot oyunu kaydet: harita acilinca bu renkle baslar.
	if (GConfig)
	{
		GConfig->SetBool(SavedSection, TEXT("Active"), true, GGameUserSettingsIni);
		GConfig->SetBool(SavedSection, TEXT("PlayerWhite"), bPlayerWhite, GGameUserSettingsIni);
		GConfig->SetString(SavedSection, TEXT("Moves"), TEXT(""), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Leave();
}

// ---------------- Hatalar ----------------

void UChessNetSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	UE_LOG(LogTemp, Warning, TEXT("[ChessNet] Ag hatasi: %s"), *ErrorString);
	DisconnectMessage = TEXT("Bağlantı koptu\nTek oyunculuya dönüldü");
	StatusText = TEXT("Bağlantı koptu");
	OnNetChanged.Broadcast();
}

void UChessNetSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	UE_LOG(LogTemp, Warning, TEXT("[ChessNet] Baglanilamadi: %s"), *ErrorString);
	DisconnectMessage = TEXT("Bağlanılamadı\nIP'yi kontrol edin");
	StatusText = TEXT("Bağlanılamadı");
	OnNetChanged.Broadcast();
}
