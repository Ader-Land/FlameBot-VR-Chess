#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ChessDemoDirector.generated.h"

class AChessBoardActor;
class AChessBrainStage;
class AChessChalkboard;
class AChessVRPawn;
class USoundBase;

/**
 * Tanitim videosu yonetmeni. Yalnizca -ChessDemo=<senaryo.txt> ile dogar; normal oyunda ve gozlukte hic calismaz.
 * Gozluk ve kontrolculerin konumunu senaryodan uretir; tas tutma / birakma / dugmeye basma oyunun kendi kodudur.
 *
 * Senaryo satiri: "<saniye> <komut> <argumanlar>", "+<saniye>" bir onceki satira goredir.
 */
UCLASS(NotPlaceable, Transient)
class FLAMEBOT_API AChessDemoDirector : public AActor
{
	GENERATED_BODY()

public:
	AChessDemoDirector();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Komut satirinda -ChessDemo= var mi. */
	static bool IsActive();
	static void SpawnIfActive(UWorld* World);
	/** Oyun sesi calindiginda cagrilir: kurguda ayni ana yerlestirmek icin gunluge yazilir. */
	static void LogSfx(const USoundBase* Sound, float Volume, float Pitch);

private:
	struct FCmd { double Time = 0.0; TArray<FString> Tok; };

	/** Bir uzvun zaman cizelgesi: [Start, Start+Dur] araliginda onceki degerden hedefe. */
	struct FHandKey
	{
		double Start = 0.0;
		double Dur = 0.3;
		bool bRest = false;          // hedef: govdeye bagli dinlenme pozu
		FVector Pos = FVector::ZeroVector;
		FRotator Rot = FRotator::ZeroRotator;
		float Arc = 0.f;             // yolun ortasinda yukselme (cm)
	};
	struct FHeadKey { double Start = 0.0; double Dur = 1.0; FVector Pos = FVector::ZeroVector; };
	struct FLookKey { double Start = 0.0; FVector Point = FVector::ZeroVector; float Speed = 6.f; };
	struct FTimed { double Time = 0.0; TFunction<void()> Fn; };

	bool LoadScript();
	void ResetTimeline();
	void Run(const FCmd& Cmd);
	void PlayMove(const FString& Uci, bool bLeft, const FString& Drop, float Lift, float Pace);
	void PressBoard(int32 ButtonId, bool bLeft);
	FTransform RestPose(bool bLeft) const;
	FTransform EvalHand(bool bLeft, double T) const;
	FVector EvalHead(double T) const;
	void AddHand(bool bLeft, const FHandKey& Key);
	void At(double Time, TFunction<void()> Fn) { Timed.Add({ Time, MoveTemp(Fn) }); }

	void StartRecording(const FString& File, bool bUi);
	void StopRecording();
	void OnFrame(int32 Width, int32 Height, const TArray<FColor>& Bitmap);

	TWeakObjectPtr<AChessBoardActor> Board;
	TWeakObjectPtr<AChessChalkboard> Chalk;
	TWeakObjectPtr<AChessVRPawn> Pawn;

	TArray<FCmd> Cmds;
	int32 NextCmd = 0;
	int32 ScriptIndex = 0; // -ChessDemo=a.txt+b.txt: pes pese oynatilir
	double Clock = 0.0;
	bool bReady = false;
	int32 WarmFrames = 0;

	TArray<FHandKey> HandKeys[2];   // 0 sag, 1 sol
	TArray<FHeadKey> HeadKeys;
	TArray<FLookKey> LookKeys;
	TArray<FTimed> Timed;

	FVector HeadPos = FVector(-620.f, 0.f, 165.f);
	FVector LookPoint = FVector(0.f, 0.f, 60.f);
	FQuat HeadRot = FQuat::Identity;
	FQuat BodyRot = FQuat::Identity;
	float HeadSpeed = 0.f;
	FVector SmoothLook = FVector::ZeroVector;
	float PointA[2] = { 0.f, 0.f };
	FVector PointS[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector PointAt[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bPointing[2] = { false, false };
	float Fov = 96.f;

	// Serbest kamera (gozluk disi cekimler)
	bool bFreeCam = false;
	TWeakObjectPtr<AChessBrainStage> Brain;
	double BrainStart = 0.0;
	FVector BrainOrigin = FVector::ZeroVector;

	void* PipeRead = nullptr;
	void* PipeWrite = nullptr;
	FProcHandle Encoder;
	FString RecFile;
	bool bRecording = false;
	bool bRecUi = false;
	int32 RecFrames = 0;
	double RecStart = 0.0;
	double RecWall = 0.0;
	double WallZero = 0.0;
	int32 RealtimeFps = 0;   // 0: sabit zaman adimi (kare kare); >0: ag cekimi, gercek zaman
	bool bWaitSeats = false; // ag cekimi: iki oyuncu da baglaninca saat baslar
	FDelegateHandle FrameHandle;

	static TWeakObjectPtr<AChessDemoDirector> Current;
};
