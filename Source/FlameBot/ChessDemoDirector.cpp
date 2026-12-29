#include "ChessDemoDirector.h"

#include "Camera/CameraComponent.h"
#include "ChessBoardActor.h"
#include "ChessBrainStage.h"
#include "ChessChalkboard.h"
#include "ChessVRPawn.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UnrealClient.h"

TWeakObjectPtr<AChessDemoDirector> AChessDemoDirector::Current;

namespace
{
	/** Insan uzanma hareketi: hizlanma ve yavaslamasi yumusak (minimum jerk). */
	double MinJerk(double A)
	{
		A = FMath::Clamp(A, 0.0, 1.0);
		return A * A * A * (10.0 + A * (-15.0 + 6.0 * A));
	}

	/** Yavas, tekrar etmeyen kucuk salinim. */
	float Sway(double T, float Seed)
	{
		return (float)(0.6 * FMath::Sin(T * 1.27 + Seed * 1.7) + 0.3 * FMath::Sin(T * 2.41 + Seed * 3.1) + 0.15 * FMath::Sin(T * 4.13 + Seed * 5.3));
	}

	FString DemoPath()
	{
		FString Path;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("ChessDemo="), Path);
#endif
		return Path;
	}
}

bool AChessDemoDirector::IsActive()
{
	static const bool bActive = !DemoPath().IsEmpty();
	return bActive;
}

void AChessDemoDirector::SpawnIfActive(UWorld* World)
{
	if (IsActive() && World && !Current.IsValid()) Current = World->SpawnActor<AChessDemoDirector>();
}

void AChessDemoDirector::LogSfx(const USoundBase* Sound, float Volume, float Pitch)
{
	if (!Current.IsValid() || !Sound || !Current->bRecording) return;
	UE_LOG(LogTemp, Display, TEXT("[DemoSfx] %.4f %s %.2f %.2f"), Current->Clock - Current->RecStart, *Sound->GetName(), Volume, Pitch);
}

AChessDemoDirector::AChessDemoDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	FParse::Value(FCommandLine::Get(), TEXT("DemoRealtime="), RealtimeFps);
	bWaitSeats = FParse::Param(FCommandLine::Get(), TEXT("DemoWaitSeats"));
}

bool AChessDemoDirector::LoadScript()
{
	TArray<FString> Lines;
	TArray<FString> Files;
	DemoPath().ParseIntoArray(Files, TEXT("+"));
	if (!Files.IsValidIndex(ScriptIndex)) return false;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Files[ScriptIndex])) return false;
	Cmds.Reset();
	NextCmd = 0;
	double Prev = 0.0;
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
		FCmd C;
		Line.ParseIntoArrayWS(C.Tok);
		if (C.Tok.Num() < 2) continue;
		const FString TimeTok = C.Tok[0];
		C.Time = TimeTok.StartsWith(TEXT("+")) ? Prev + FCString::Atod(*TimeTok.Mid(1)) : FCString::Atod(*TimeTok);
		Prev = C.Time;
		C.Tok.RemoveAt(0);
		Cmds.Add(MoveTemp(C));
	}
	Cmds.StableSort([](const FCmd& A, const FCmd& B) { return A.Time < B.Time; });
	return Cmds.Num() > 0;
}

void AChessDemoDirector::ResetTimeline()
{
	Clock = 0.0;
	for (TArray<FHandKey>& K : HandKeys) K.Reset();
	HeadKeys.Reset();
	LookKeys.Reset();
	Timed.Reset();
	bPointing[0] = bPointing[1] = false;
	PointA[0] = PointA[1] = 0.f;
	bFreeCam = false;
	Fov = 96.f;
	HeadPos = FVector(-620.f, 0.f, 165.f);
	LookPoint = SmoothLook = FVector(0.f, 0.f, 60.f);
	HeadKeys.Add({ 0.0, 0.0, HeadPos });
	LookKeys.Add({ 0.0, LookPoint, 100.f });
	HeadRot = BodyRot = (LookPoint - HeadPos).Rotation().Quaternion();
	if (Brain.IsValid()) Brain->Destroy();
}

FTransform AChessDemoDirector::RestPose(bool bLeft) const
{
	// Eller bel hizasinda, govdenin onunde; kontrolcu hafif asagi bakar.
	const float Side = bLeft ? -1.f : 1.f;
	const FVector Local(38.f, Side * 21.f, -47.f);
	const FQuat Rot = BodyRot * FRotator(8.f, -Side * 7.f, Side * 9.f).Quaternion();
	return FTransform(Rot, HeadPos + BodyRot.RotateVector(Local));
}

FTransform AChessDemoDirector::EvalHand(bool bLeft, double T) const
{
	const FTransform Rest = RestPose(bLeft);
	FTransform Cur = Rest;
	for (const FHandKey& K : HandKeys[bLeft ? 1 : 0])
	{
		if (T < K.Start) break;
		const FTransform Target = K.bRest ? Rest : FTransform(K.Rot, K.Pos);
		const double Raw = K.Dur > 0.0 ? FMath::Clamp((T - K.Start) / K.Dur, 0.0, 1.0) : 1.0;
		const float A = (float)MinJerk(Raw);
		FVector P = FMath::Lerp(Cur.GetLocation(), Target.GetLocation(), A);
		P.Z += K.Arc * FMath::Sin(A * PI);
		Cur = FTransform(FQuat::Slerp(Cur.GetRotation(), Target.GetRotation(), A), P);
	}
	return Cur;
}

FVector AChessDemoDirector::EvalHead(double T) const
{
	FVector P = HeadKeys.Num() ? HeadKeys[0].Pos : HeadPos;
	for (const FHeadKey& K : HeadKeys)
	{
		if (T < K.Start) break;
		P = FMath::Lerp(P, K.Pos, MinJerk(K.Dur > 0.0 ? (T - K.Start) / K.Dur : 1.0));
	}
	return P;
}

void AChessDemoDirector::AddHand(bool bLeft, const FHandKey& Key)
{
	HandKeys[bLeft ? 1 : 0].Add(Key);
}

void AChessDemoDirector::PlayMove(const FString& Uci, bool bLeft, const FString& Drop, float Lift, float Pace)
{
	AChessBoardActor* B = Board.Get();
	if (!B || Uci.Len() < 4) return;
	FBox Box;
	if (!B->DemoPieceBounds(Uci.Left(2), Box))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Demo] %s: tas yok"), *Uci);
		return;
	}
	const FVector From = B->DemoSquare(Uci.Left(2));
	const FVector To = B->DemoSquare(Drop.IsEmpty() ? Uci.Mid(2, 2) : Drop);
	const float Fwd = B->IsPlayerWhite() ? 1.f : -1.f;
	const float Side = (bLeft ? -1.f : 1.f) * Fwd;
	const float Eye = 165.f;

	// Oyuncu tasin arkasinda, iki sutunun arasinda durur (arkadaki taslarin icinden gecmez).
	auto Stand = [&](const FVector& Sq) { return FVector(Sq.X - Fwd * 66.f, Sq.Y - Side * 50.f, Eye); };
	const float GrabZ = FMath::Min(Box.Max.Z - 9.f, 118.f);
	// Kontrolcu tasin yuzeyinde, oyuncuya bakan yanda kalir; icine girmez.
	const FVector GrabPos(From.X - Fwd * 19.f, From.Y - Side * 13.f, GrabZ);
	const FRotator GrabRot(14.f, (Fwd > 0.f ? 0.f : 180.f) + (bLeft ? -1.f : 1.f) * 22.f, (bLeft ? 1.f : -1.f) * 10.f);

	const double T0 = Clock;
	const float Walk1 = FVector::Dist2D(HeadPos, Stand(From));
	const double D1 = FMath::Max(0.55, (0.45 + Walk1 / 190.0)) / Pace;
	HeadKeys.Add({ T0, D1, Stand(From) });
	// Geri yururken bas arkaya donmez; tasa ancak hizasina gelince bakilir.
	const bool bBackwards = (Stand(From).X - HeadPos.X) * Fwd < -40.f;
	if (bBackwards) LookKeys.Add({ T0, FVector(HeadPos.X + Fwd * 260.f, From.Y, 40.f), 3.f });
	LookKeys.Add({ T0 + (bBackwards ? D1 * 0.55 : 0.0), FVector(From.X + Fwd * 45.f, From.Y - Side * 6.f, GrabZ - 12.f), 5.f });

	const double TReach = T0 + FMath::Max(0.05, D1 - 0.40);
	AddHand(bLeft, { TReach, 0.62 / Pace, false, GrabPos, GrabRot, 5.f });
	const double TGrip = TReach + 0.62 / Pace + 0.10;
	At(TGrip, [this, bLeft]() { if (Pawn.IsValid()) Pawn->DemoGrip(bLeft, true); });

	// Kaldir, tasi, indir.
	const FVector Up(0.f, 0.f, Lift);
	const double TLift = TGrip + 0.12;
	AddHand(bLeft, { TLift, 0.55 / Pace, false, GrabPos + Up, GrabRot, 0.f });
	const FVector Delta(To.X - From.X, To.Y - From.Y, 0.f);
	const float Dist = Delta.Size2D();
	const double D2 = (0.75 + Dist / 210.0) / Pace;
	const double TCarry = TLift + 0.42 / Pace;
	LookKeys.Add({ TLift + 0.15, FVector(To.X + Fwd * 70.f, To.Y - Side * 6.f, 45.f), 4.f });
	HeadKeys.Add({ TCarry, D2, Stand(To) });
	AddHand(bLeft, { TCarry + 0.04, D2, false, GrabPos + Up + Delta, GrabRot, 4.f });
	const double TLower = TCarry + D2 - 0.05;
	AddHand(bLeft, { TLower, 0.45 / Pace, false, GrabPos + Delta + FVector(0.f, 0.f, 4.f), GrabRot, 0.f });
	const double TDrop = TLower + 0.45 / Pace + 0.08;
	At(TDrop, [this, bLeft]() { if (Pawn.IsValid()) Pawn->DemoGrip(bLeft, false); });
	AddHand(bLeft, { TDrop + 0.10, 0.55, false, GrabPos + Delta + FVector(-Fwd * 14.f, -Side * 6.f, 8.f), GrabRot, 0.f });
	AddHand(bLeft, { TDrop + 0.50, 0.75, true });
	UE_LOG(LogTemp, Display, TEXT("[Demo] %.2f play %s biter %.2f"), Clock, *Uci, TDrop + 0.7);
}

void AChessDemoDirector::PressBoard(int32 ButtonId, bool bLeft)
{
	FVector Target;
	if (!Chalk.IsValid() || !Chalk->DemoButtonLocation(ButtonId, Target))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Demo] dugme yok: %d"), ButtonId);
		return;
	}
	const int32 H = bLeft ? 1 : 0;
	PointAt[H] = Target;
	bPointing[H] = true;
	LookKeys.Add({ Clock, FMath::Lerp(Target, Chalk->GetActorLocation(), 0.75f), 4.f });
	At(Clock + 0.95, [this, bLeft]() { if (Pawn.IsValid()) Pawn->DemoTrigger(bLeft); });
	At(Clock + 1.45, [this, H]() { bPointing[H] = false; });
}

void AChessDemoDirector::Run(const FCmd& Cmd)
{
	const TArray<FString>& T = Cmd.Tok;
	auto Num = [&](int32 i, double Def = 0.0) { return T.IsValidIndex(i) ? FCString::Atod(*T[i]) : Def; };
	auto Vec = [&](int32 i) { return FVector(Num(i), Num(i + 1), Num(i + 2)); };
	const FString& C = T[0];
	const bool bLeft = T.IsValidIndex(1) && T[1] == TEXT("L");

	if (C == TEXT("head")) HeadKeys.Add({ Clock, Num(4, 1.0), Vec(1) });                  // head x y z sure
	else if (C == TEXT("look")) LookKeys.Add({ Clock, Vec(1), (float)Num(4, 5.0) });       // look x y z hiz
	else if (C == TEXT("hand")) AddHand(bLeft, { Clock, Num(5, 0.6), false, Vec(2), FRotator(Num(6), Num(7), Num(8)), (float)Num(9) });
	else if (C == TEXT("rest")) AddHand(bLeft, { Clock, Num(2, 0.7), true });
	else if (C == TEXT("grip")) { if (Pawn.IsValid()) Pawn->DemoGrip(bLeft, Num(2) != 0.0); }
	else if (C == TEXT("trigger")) { if (Pawn.IsValid()) Pawn->DemoTrigger(bLeft); }
	else if (C == TEXT("point")) { bPointing[bLeft ? 1 : 0] = Num(2) != 0.0; PointAt[bLeft ? 1 : 0] = Vec(3); } // point R 1 x y z
	else if (C == TEXT("press")) PressBoard((int32)Num(2), bLeft);                          // press R <dugme>
	else if (C == TEXT("play"))                                                            // play R e2e4 [birakilan kare|-] [kaldirma] [tempo]
	{
		const FString Drop = T.IsValidIndex(3) && T[3] != TEXT("-") ? T[3] : FString();
		PlayMove(T.IsValidIndex(2) ? T[2] : FString(), bLeft, Drop, (float)Num(4, 45.0), (float)Num(5, 1.0));
	}
	else if (C == TEXT("bot")) { if (Board.IsValid() && T.IsValidIndex(1)) Board->DemoBotMove(T[1]); }
	else if (C == TEXT("holdbot")) { if (Board.IsValid()) Board->bDemoHoldBot = Num(1) != 0.0; }
	else if (C == TEXT("newgame")) { if (Board.IsValid()) Board->StartNewGameAs(Num(1, 1.0) != 0.0); }
	else if (C == TEXT("setup")) { if (Board.IsValid()) { TArray<FString> M(T); M.RemoveAt(0); Board->DemoSetup(M); } } // setup e2e4 e7e5 ...
	else if (C == TEXT("netmove")) { if (Board.IsValid() && T.IsValidIndex(1)) Board->DemoNetMove(T[1]); }
	else if (C == TEXT("request")) { if (Board.IsValid()) Board->DemoRequest((int32)Num(1)); }
	else if (C == TEXT("resolve")) { if (Board.IsValid()) Board->HostResolveRequest(Num(1) != 0.0); }
	else if (C == TEXT("clock")) { if (Board.IsValid()) Board->HostToggleClock(); }
	else if (C == TEXT("pname")) { if (Board.IsValid()) Board->HostSetPlayerName(Num(1) != 0.0, FString::Join(TArrayView<const FString>(T).RightChop(2), TEXT(" "))); }
	else if (C == TEXT("fen")) { if (Board.IsValid()) Board->DemoLoadFen(FString::Join(TArrayView<const FString>(T).RightChop(1), TEXT(" "))); }
	else if (C == TEXT("promo"))                                                           // promo R <secenek>: elle sec
	{
		FVector P;
		if (Board.IsValid() && Board->DemoPromoLocation((int32)Num(2), P))
		{
			const FVector Dir = (P - HeadPos).GetSafeNormal2D();
			LookKeys.Add({ Clock, P, 4.f });
			AddHand(bLeft, { Clock, 0.7, false, P - Dir * 16.f, FRotator(14.f, Dir.Rotation().Yaw, 0.f), 4.f });
			At(Clock + 0.95, [this, bLeft]() { if (Pawn.IsValid()) Pawn->DemoGrip(bLeft, true); });
			At(Clock + 1.15, [this, bLeft]() { if (Pawn.IsValid()) Pawn->DemoGrip(bLeft, false); });
			AddHand(bLeft, { Clock + 1.5, 0.7, true });
		}
		else UE_LOG(LogTemp, Warning, TEXT("[Demo] terfi secenegi yok"));
	}
	else if (C == TEXT("fov")) Fov = (float)Num(1, 96.0);
	else if (C == TEXT("free")) bFreeCam = Num(1) != 0.0;                                  // 1: eller gizli, serbest kamera
	else if (C == TEXT("brain") && T.IsValidIndex(1))                                      // brain <dosya> x y z [baslangic sn]
	{
		if (Brain.IsValid()) Brain->Destroy();
		BrainOrigin = Vec(2);
		BrainStart = Clock - Num(5);
		Brain = GetWorld()->SpawnActor<AChessBrainStage>(BrainOrigin, FRotator::ZeroRotator);
		if (Brain.IsValid() && !Brain->Load(T[1])) UE_LOG(LogTemp, Error, TEXT("[Demo] beyin sahnesi okunamadi: %s"), *T[1]);
	}
	else if (C == TEXT("exec")) { if (GEngine) GEngine->Exec(GetWorld(), *FString::Join(TArrayView<const FString>(T).RightChop(1), TEXT(" "))); }
	else if (C == TEXT("rec")) { if (T.IsValidIndex(1) && T[1] != TEXT("0")) StartRecording(T[1], Num(2) != 0.0); else StopRecording(); }
	else if (C == TEXT("quit")) {
		StopRecording();
		++ScriptIndex;
		if (LoadScript()) ResetTimeline();
		else FPlatformMisc::RequestExit(false);
	}
	else UE_LOG(LogTemp, Warning, TEXT("[Demo] bilinmeyen komut: %s"), *C);
}

void AChessDemoDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bReady)
	{
		Pawn = Cast<AChessVRPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
		Board = Cast<AChessBoardActor>(UGameplayStatics::GetActorOfClass(this, AChessBoardActor::StaticClass()));
		Chalk = Cast<AChessChalkboard>(UGameplayStatics::GetActorOfClass(this, AChessChalkboard::StaticClass()));
		if (!Pawn.IsValid() || !Board.IsValid()) return;
		// Golgelendiriciler ve dokular yerlessin diye birkac kare beklenir.
		if (!bWaitSeats && ++WarmFrames < 90) return;
		if (bWaitSeats)
		{
			// Uc cihazin sifir ani ayni olsun: hakem iki oyuncu yerlestikten sonra saati baslatir, herkes onu bekler.
			if (Board->GetNetState().SeatMask != 3) return;
			if (Board->IsSpectatorHost())
			{
				if (WallZero <= 0.0) WallZero = FPlatformTime::Seconds();
				if (FPlatformTime::Seconds() - WallZero < 14.0) return;
				if (!Board->GetClock().bRunning) Board->HostToggleClock();
			}
			if (!Board->GetClock().bRunning) return;
		}
		if (!LoadScript())
		{
			UE_LOG(LogTemp, Error, TEXT("[Demo] senaryo okunamadi: %s"), *DemoPath());
			SetActorTickEnabled(false);
			FPlatformMisc::RequestExit(false);
			return;
		}
		if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
		Pawn->AddTickPrerequisiteActor(this);
		Board->AddTickPrerequisiteActor(this);
		ResetTimeline();
		if (Chalk.IsValid()) UE_LOG(LogTemp, Display, TEXT("[Demo] kara tahta %s"), *Chalk->GetActorLocation().ToString());
		WallZero = FPlatformTime::Seconds();
		bReady = true;
	}
	else
	{
		Clock = RealtimeFps > 0 ? FPlatformTime::Seconds() - WallZero : Clock + DeltaSeconds;
	}

	while (NextCmd < Cmds.Num() && Cmds[NextCmd].Time <= Clock + 1e-6)
	{
		const FCmd Cmd = Cmds[NextCmd++];
		Run(Cmd);
	}
	for (int32 i = 0; i < Timed.Num(); )
	{
		if (Timed[i].Time > Clock) { ++i; continue; }
		const TFunction<void()> Fn = Timed[i].Fn;
		Timed.RemoveAt(i);
		Fn();
	}

	// Bas: konum cizelgeden, bakis hedefe yumusak takip.
	const FVector Prev = HeadPos;
	HeadPos = EvalHead(Clock);
	if (DeltaSeconds > 0.f) HeadSpeed = FMath::FInterpTo(HeadSpeed, (float)FVector::Dist(Prev, HeadPos) / DeltaSeconds, DeltaSeconds, 6.f);
	float LookSpeed = 5.f;
	for (const FLookKey& K : LookKeys)
	{
		if (Clock < K.Start) break;
		LookPoint = K.Point;
		LookSpeed = K.Speed;
	}
	const float LookA = 1.f - FMath::Exp(-LookSpeed * DeltaSeconds);
	SmoothLook = LookSpeed >= 50.f ? LookPoint : FMath::Lerp(SmoothLook, LookPoint, LookA);
	const FQuat Want = (SmoothLook - HeadPos).Rotation().Quaternion();
	HeadRot = LookSpeed >= 50.f ? Want : FQuat::Slerp(HeadRot, Want, 1.f - FMath::Exp(-9.f * DeltaSeconds)).GetNormalized();
	const FQuat WantBody = FRotator(0.f, HeadRot.Rotator().Yaw, 0.f).Quaternion();
	BodyRot = LookSpeed >= 50.f ? WantBody : FQuat::Slerp(BodyRot, WantBody, 1.f - FMath::Exp(-3.5f * DeltaSeconds)).GetNormalized();

	const float Live = bFreeCam ? 0.f : 1.f;
	const FVector SwayPos = Live * FVector(Sway(Clock, 1.f) * 0.6f, Sway(Clock, 2.f) * 0.7f, Sway(Clock, 3.f) * 0.4f
		+ FMath::Sin(Clock * 10.5) * 0.55f * FMath::Clamp(HeadSpeed / 140.f, 0.f, 1.f));
	const FRotator SwayRot(Live * Sway(Clock, 4.f) * 0.35f, Live * Sway(Clock, 5.f) * 0.45f, Live * Sway(Clock, 6.f) * 0.35f);
	const FTransform Head(HeadRot * SwayRot.Quaternion(), HeadPos + SwayPos);

	FTransform Hands[2], Aims[2];
	for (int32 H = 0; H < 2; ++H)
	{
		const bool bL = H == 1;
		FTransform Hand = EvalHand(bL, Clock);
		// Lazerle isaret etme: el hafifce one uzanir, kontrolcu hedefe doner.
		if (bPointing[H] && PointA[H] < 0.01f) PointS[H] = PointAt[H];
		PointS[H] = FMath::Lerp(PointS[H], PointAt[H], 1.f - FMath::Exp(-8.f * DeltaSeconds));
		PointA[H] = FMath::FInterpTo(PointA[H], bPointing[H] ? 1.f : 0.f, DeltaSeconds, 7.f);
		if (PointA[H] > 0.001f)
		{
			const float Side = bL ? -1.f : 1.f;
			const FVector P = HeadPos + BodyRot.RotateVector(FVector(46.f, Side * 17.f, -30.f));
			const FQuat R = (PointS[H] - P).Rotation().Quaternion() * FRotator(40.f, 0.f, 0.f).Quaternion();
			Hand = FTransform(FQuat::Slerp(Hand.GetRotation(), R, PointA[H]), FMath::Lerp(Hand.GetLocation(), P, PointA[H]));
		}
		Hand.AddToTranslation(FVector(Sway(Clock, 7.f + H), Sway(Clock, 9.f + H), Sway(Clock, 11.f + H)) * 0.35f);
		Hand.SetRotation(Hand.GetRotation() * FRotator(Sway(Clock, 13.f + H) * 0.8f, Sway(Clock, 15.f + H) * 0.8f, 0.f).Quaternion());
		Hands[H] = Hand;
		const FQuat AimRot = PointA[H] > 0.6f ? (PointS[H] - Hand.GetLocation()).Rotation().Quaternion() : Hand.GetRotation() * FRotator(-40.f, 0.f, 0.f).Quaternion();
		Aims[H] = FTransform(AimRot, Hand.GetLocation() + AimRot.RotateVector(FVector(6.f, 0.f, 0.f)));
	}

	if (Brain.IsValid()) Brain->SetTime(Clock - BrainStart);
	if (Pawn.IsValid()) Pawn->DemoSetPose(Head, Hands[1], Hands[0], Aims[1], Aims[0], Fov, !bFreeCam);
	const bool bDue = RealtimeFps <= 0 || (FPlatformTime::Seconds() - RecWall) * RealtimeFps >= RecFrames;
	if (bRecording && bDue) FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::GetPath(RecFile), TEXT("kare.png")), bRecUi, false);
}

void AChessDemoDirector::StartRecording(const FString& File, bool bUi)
{
	StopRecording();
	RecFile = File;
	bRecUi = bUi;
	RecFrames = 0;
	bRecording = true;
	RecStart = Clock;
	RecWall = FPlatformTime::Seconds();
	FrameHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &AChessDemoDirector::OnFrame);
	UE_LOG(LogTemp, Display, TEXT("[Demo] kayit basladi %.3f %s"), Clock, *File);
}

void AChessDemoDirector::OnFrame(int32 Width, int32 Height, const TArray<FColor>& Bitmap)
{
	if (!bRecording) return;
	if (!Encoder.IsValid())
	{
		FString Exe;
		FParse::Value(FCommandLine::Get(), TEXT("DemoFfmpeg="), Exe);
		if (!FPlatformProcess::CreatePipe(PipeRead, PipeWrite, true)) { bRecording = false; return; }
		const int32 Fps = RealtimeFps > 0 ? RealtimeFps : FMath::RoundToInt(1.0 / FApp::GetFixedDeltaTime());
		const TCHAR* Codec = RealtimeFps > 0 ? TEXT("h264_nvenc -preset p4 -rc constqp -qp 17") : TEXT("libx264 -preset veryfast -crf 13");
		const FString Args = FString::Printf(TEXT("-y -loglevel error -f rawvideo -pix_fmt bgra -s %dx%d -r %d -i - -c:v %s -pix_fmt yuv420p \"%s\""), Width, Height, Fps, Codec, *RecFile);
		Encoder = FPlatformProcess::CreateProc(*Exe, *Args, false, true, true, nullptr, 0, nullptr, nullptr, PipeRead);
		if (!Encoder.IsValid())
		{
			UE_LOG(LogTemp, Error, TEXT("[Demo] ffmpeg acilamadi: %s"), *Exe);
			bRecording = false;
			return;
		}
	}
	// Gercek zamanda geciken kareler tekrar yazilir: video suresi saatle ayni kalir.
	const int32 Copies = RealtimeFps > 0 ? FMath::Clamp(FMath::FloorToInt((FPlatformTime::Seconds() - RecWall) * RealtimeFps) + 1 - RecFrames, 0, RealtimeFps) : 1;
	for (int32 Copy = 0; Copy < Copies; ++Copy)
	{
	const uint8* Data = reinterpret_cast<const uint8*>(Bitmap.GetData());
	int64 Left = (int64)Bitmap.Num() * 4;
	while (Left > 0)
	{
		int32 Written = 0;
		const int32 Chunk = (int32)FMath::Min<int64>(Left, 1 << 20);
		if (!FPlatformProcess::WritePipe(PipeWrite, Data, Chunk, &Written) || Written <= 0)
		{
			UE_LOG(LogTemp, Error, TEXT("[Demo] kare yazilamadi (%d)"), RecFrames);
			bRecording = false;
			return;
		}
		Data += Written;
		Left -= Written;
	}
	++RecFrames;
	}
}

void AChessDemoDirector::StopRecording()
{
	if (FrameHandle.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(FrameHandle);
	FrameHandle.Reset();
	if (Encoder.IsValid())
	{
		FPlatformProcess::ClosePipe(PipeRead, PipeWrite); // girdi biter, ffmpeg dosyayi kapatir
		PipeRead = PipeWrite = nullptr;
		FPlatformProcess::WaitForProc(Encoder);
		FPlatformProcess::CloseProc(Encoder);
		Encoder.Reset();
		UE_LOG(LogTemp, Display, TEXT("[Demo] kayit bitti: %d kare %s"), RecFrames, *RecFile);
	}
	bRecording = false;
}

void AChessDemoDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopRecording();
	Super::EndPlay(EndPlayReason);
}
