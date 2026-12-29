#include "Backend/BackendDev.h"
#include "Backend/FlameBackend.h"
#include "Backend/IgnisBackend.h"
#include "BoardHash/BoardHash.h"

#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    std::vector<std::string> Split(const std::string& S)
    {
        std::vector<std::string> Out;
        std::istringstream Ss(S);
        std::string Tok;
        while (Ss >> Tok) Out.push_back(Tok);
        return Out;
    }

    FString F(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

    /** "e2e4 e7e8q" -> {"e2e4","e7e8"} (terfi harfi atilir; motorlar terfi varyantlarini farkli listeler). */
    std::set<std::string> FromToSet(const std::string& All)
    {
        std::set<std::string> Out;
        for (const std::string& M : Split(All)) Out.insert(M.substr(0, 4));
        return Out;
    }

    /** Terfi hamlelerini 4 varyanta acar; digerleri oldugu gibi. */
    std::vector<std::string> ExpandMoves(const std::string& All)
    {
        std::vector<std::string> Out;
        std::set<std::string> Seen;
        for (const std::string& M : Split(All))
        {
            const std::string Base = M.substr(0, 4);
            if (M.size() >= 5)
            {
                if (!Seen.insert(Base).second) continue;
                for (const char* P : { "q", "r", "b", "n" }) Out.push_back(Base + P);
            }
            else
            {
                Out.push_back(M);
            }
        }
        return Out;
    }

    std::string FenKey(const std::string& Fen)
    {
        const std::vector<std::string> P = Split(Fen);
        return P.size() >= 2 ? P[0] + " " + P[1] : Fen;
    }

    std::string CastleField(const std::string& Fen)
    {
        const std::vector<std::string> P = Split(Fen);
        std::string C = P.size() >= 3 ? P[2] : "-";
        if (C == "-") return C;
        std::sort(C.begin(), C.end());
        return C;
    }

    // Perft sayilari (https://www.chessprogramming.org/Perft_Results)
    struct FPerftRef { const char* Name; const char* Fen; int64 D1, D2, D3; };
    const FPerftRef GPerft[] = {
        { "baslangic", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 20, 400, 8902 },
        { "kiwipete",  "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 48, 2039, 97862 },
        { "poz3",      "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 14, 191, 2812 },
        { "poz4",      "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 6, 264, 9467 },
        { "poz5",      "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 44, 1486, 62379 },
    };

    /** Yol tekrar oynatilarak perft: motorlarda "geri al" yok. Hata (reddedilen hamle) -> -1. */
    int64 Perft(IChessBackend& B, const std::string& RootFen, std::vector<std::string>& Path, int Depth)
    {
        B.SetPosition(RootFen);
        for (const std::string& M : Path)
        {
            if (!B.MakeMove(M)) return -1;
        }
        const std::vector<std::string> Moves = ExpandMoves(B.GetAllLegalMoves());
        if (Depth == 1) return (int64)Moves.size();

        int64 Total = 0;
        for (const std::string& M : Moves)
        {
            Path.push_back(M);
            const int64 N = Perft(B, RootFen, Path, Depth - 1);
            Path.pop_back();
            if (N < 0) return -1;
            Total += N;
        }
        return Total;
    }

    const char* GStartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    // Rastgele oyunlara baslangic noktalari (rok, en passant, terfi, baglanma).
    const char* GRandomStarts[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r3k2r/pppppppp/8/8/8/8/PPPPPPPP/R3K2R w KQkq - 0 1",
        "7k/1PPP4/8/8/8/8/4ppp1/K7 w - - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    };
}

FString FlameBackendDev::RunCrossCheck(int32 Games, int32 Seed)
{
    FString Out;
    TSharedRef<FIgnisBackend> Ignis = MakeShared<FIgnisBackend>();
    TSharedRef<FFlameBackend> Flame = MakeShared<FFlameBackend>();
    if (!Ignis->IsOk()) return TEXT("HATA: Ignis baslatilamadi\n");

    // 1) Perft
    Out += TEXT("== PERFT (referans sayilarla) ==\n");
    int PerftFail[2] = { 0, 0 };
    for (const FPerftRef& R : GPerft)
    {
        const int64 Ref[3] = { R.D1, R.D2, R.D3 };
        IChessBackend* Engines[2] = { Ignis.operator->(), Flame.operator->() };
        for (int E = 0; E < 2; ++E)
        {
            FString Line = FString::Printf(TEXT("%-9s %-8s"), UTF8_TO_TCHAR(R.Name), UTF8_TO_TCHAR(Engines[E]->Name()));
            for (int D = 1; D <= 3; ++D)
            {
                std::vector<std::string> Path;
                const int64 N = Perft(*Engines[E], R.Fen, Path, D);
                const bool bOk = (N == Ref[D - 1]);
                if (!bOk) ++PerftFail[E];
                Line += FString::Printf(TEXT("  d%d=%lld%s"), D, N, bOk ? TEXT("") : *FString::Printf(TEXT("(beklenen %lld)"), Ref[D - 1]));
            }
            Out += Line + TEXT("\n");
        }
    }
    Out += FString::Printf(TEXT("perft hata: Ignis=%d FlameBot=%d\n"), PerftFail[0], PerftFail[1]);

    // 2) Rastgele oyunlar: yasal hamle kumeleri, durum, FEN karsilastirmasi
    Out += TEXT("\n== RASTGELE OYUNLAR ==\n");
    std::map<std::string, int> DiffCount;
    int TotalPlies = 0, Shown = 0, GamesWithDiff = 0;
    for (int32 G = 0; G < Games; ++G)
    {
        FRandomStream Rng(Seed + G * 7919);
        const char* Start = GRandomStarts[G % UE_ARRAY_COUNT(GRandomStarts)];
        Ignis->NewGame(); Flame->NewGame();
        if (G % UE_ARRAY_COUNT(GRandomStarts) != 0) { Ignis->SetPosition(Start); Flame->SetPosition(Start); }

        bool bDiffInGame = false;
        std::string Played; // bu oyunda oynanan hamleler (hata ayiklama)
        for (int Ply = 0; Ply < 200; ++Ply)
        {
            const std::string AllI = Ignis->GetAllLegalMoves();
            const std::string AllF = Flame->GetAllLegalMoves();
            const std::string FenI = Ignis->GetFEN();
            const std::string FenF = Flame->GetFEN();

            auto Report = [&](const char* Kind, const FString& Detail)
            {
                DiffCount[Kind]++;
                bDiffInGame = true;
                if (Shown++ < 25)
                {
                    Out += FString::Printf(TEXT("[oyun %d ply %d] %s: %s\n   FEN(Ignis)=%s\n   FEN(Flame)=%s\n   hamleler=%s\n"),
                        G, Ply, UTF8_TO_TCHAR(Kind), *Detail, UTF8_TO_TCHAR(FenI.c_str()), UTF8_TO_TCHAR(FenF.c_str()), UTF8_TO_TCHAR(Played.c_str()));
                }
            };

            const std::set<std::string> SetI = FromToSet(AllI), SetF = FromToSet(AllF);
            if (SetI != SetF)
            {
                FString OnlyI, OnlyF;
                for (const std::string& M : SetI) if (!SetF.count(M)) OnlyI += F(M) + TEXT(" ");
                for (const std::string& M : SetF) if (!SetI.count(M)) OnlyF += F(M) + TEXT(" ");
                Report("hamle-kumesi", FString::Printf(TEXT("yalniz Ignis: [%s] yalniz FlameBot: [%s]"), *OnlyI, *OnlyF));
                break;
            }
            if (Ignis->GetGameState() != Flame->GetGameState())
            {
                Report("durum", FString::Printf(TEXT("Ignis=%d FlameBot=%d"), Ignis->GetGameState(), Flame->GetGameState()));
                break;
            }
            if (Ignis->IsInCheck() != Flame->IsInCheck())
            {
                Report("sah", TEXT("sah bilgisi farkli"));
                break;
            }
            if (FenKey(FenI) != FenKey(FenF))
            {
                Report("fen-dizilis", TEXT("tas dizilisi/sira farkli"));
                break;
            }
            if (CastleField(FenI) != CastleField(FenF))
            {
                Report("rok-hakki", FString::Printf(TEXT("Ignis=%s FlameBot=%s"), UTF8_TO_TCHAR(CastleField(FenI).c_str()), UTF8_TO_TCHAR(CastleField(FenF).c_str())));
                // rok hakki farki oyunu bozmaz; devam
            }

            if (Ignis->GetGameState() != 0) break;
            const std::vector<std::string> Moves = ExpandMoves(AllI);
            if (Moves.empty()) break;
            const std::string& Pick = Moves[Rng.RandRange(0, (int32)Moves.size() - 1)];
            const bool bI = Ignis->MakeMove(Pick);
            const bool bF = Flame->MakeMove(Pick);
            if (!bI || !bF)
            {
                Report("hamle-reddi", FString::Printf(TEXT("%s: Ignis=%d FlameBot=%d"), UTF8_TO_TCHAR(Pick.c_str()), bI, bF));
                break;
            }
            Played += Pick + " ";
            ++TotalPlies;
        }
        if (bDiffInGame) ++GamesWithDiff;
    }
    Out += FString::Printf(TEXT("\noyun=%d ply=%d farkli-oyun=%d\n"), Games, TotalPlies, GamesWithDiff);
    for (const auto& Kv : DiffCount) Out += FString::Printf(TEXT("  %s: %d\n"), UTF8_TO_TCHAR(Kv.first.c_str()), Kv.second);
    Out += TEXT("BITTI\n");
    return Out;
}

void FlameBackendDev::RunDepth(const FString& OutPath, bool bIgnis, int32 LimitMs)
{
    static const struct { const char* Name; const char* Fen; } Positions[] = {
        { "Baslangic",   "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" },
        { "Oyun ortasi", "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/3P1N2/PPP2PPP/RNBQK2R w KQkq - 0 1" },
        { "Kiwipete",    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1" },
        { "Oyun sonu",   "8/5k2/3p4/1p1Pp2p/pP2Pp1P/P4P1K/8/8 b - - 0 1" },
    };
    auto Write = [&OutPath](const FString& Line)
    {
        FFileHelper::SaveStringToFile(Line + TEXT("\n"), *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
    };
    TSharedPtr<FIgnisBackend> Ignis;
    TSharedPtr<IChessBackend> E;
    if (bIgnis) { Ignis = MakeShared<FIgnisBackend>(); E = Ignis; }
    else E = MakeShared<FFlameBackend>();

    Write(TEXT("DEPTH motor;konum;derinlik;ortanca_ms;dugum;hamle"));
    for (const auto& P : Positions)
    {
        for (int32 D = 1; D <= 14; ++D)
        {
            TArray<double> V;
            std::string Mv;
            for (int32 K = 0; K < 3; ++K)
            {
                E->NewGame();
                if (!bIgnis) BoardHash::clear();
                E->SetPosition(P.Fen);
                const double T0 = FPlatformTime::Seconds();
                Mv = E->GetBestMove(1000000, D);
                V.Add((FPlatformTime::Seconds() - T0) * 1000.0);
                if (V[0] > 3000.0) break;
            }
            V.Sort();
            const double Median = V[V.Num() / 2];
            Write(FString::Printf(TEXT("DEPTH %s;%s;%d;%.2f;%llu;%s"), bIgnis ? TEXT("ignis") : TEXT("flame"), UTF8_TO_TCHAR(P.Name), D, Median,
                (unsigned long long)(Ignis ? Ignis->LastNodes() : 0), UTF8_TO_TCHAR(Mv.c_str())));
            if (Median > LimitMs) break;
        }
    }
    Write(TEXT("BITTI"));
}

FString FlameBackendDev::RunMatch(int32 TimeMs, int32 Depth, int32 Games)
{
    static const char* Openings[] = {
        "e2e4 e7e5", "d2d4 d7d5", "c2c4 e7e6", "g1f3 d7d5", "e2e4 c7c5", "d2d4 g8f6", "c2c4 c7c5", "e2e4 e7e6",
    };
    FString Out;
    TSharedRef<FIgnisBackend> Ignis = MakeShared<FIgnisBackend>();
    TSharedRef<FFlameBackend> Flame = MakeShared<FFlameBackend>();
    if (!Ignis->IsOk()) return TEXT("HATA: Ignis baslatilamadi\n");

    double Score[2] = { 0, 0 };           // 0 = Ignis, 1 = FlameBot
    int Wins[2] = { 0, 0 }, Draws = 0, Aborted = 0;
    double TotalSec[2] = { 0, 0 }, MaxSec[2] = { 0, 0 };
    int MoveCount[2] = { 0, 0 }, Overshoot[2] = { 0, 0 };

    for (int32 G = 0; G < Games; ++G)
    {
        const bool bIgnisWhite = (G % 2 == 0);
        const char* Opening = Openings[(G / 2) % UE_ARRAY_COUNT(Openings)];
        Ignis->NewGame(); Flame->NewGame();
        for (const std::string& M : Split(Opening)) { Ignis->MakeMove(M); Flame->MakeMove(M); }

        std::map<std::string, int> Seen;
        int Result = 0; // 1 = Ignis kazandi, -1 = FlameBot kazandi, 0 = beraberlik, 2 = iptal
        FString Note = TEXT("ply-siniri");
        int Ply = 0;
        for (; Ply < 220; ++Ply)
        {
            const bool bWhiteToMove = (Ignis->GetTurn() == 'w');
            const bool bIgnisMoves = (bWhiteToMove == bIgnisWhite);
            IChessBackend& Mover = bIgnisMoves ? static_cast<IChessBackend&>(*Ignis) : static_cast<IChessBackend&>(*Flame);
            const int Who = bIgnisMoves ? 0 : 1;

            const double T0 = FPlatformTime::Seconds();
            const std::string Mv = Mover.GetBestMove(TimeMs, Depth);
            const double Dt = FPlatformTime::Seconds() - T0;
            TotalSec[Who] += Dt; MaxSec[Who] = FMath::Max(MaxSec[Who], Dt); ++MoveCount[Who];
            if (Dt * 1000.0 > TimeMs + 150) ++Overshoot[Who];

            if (Mv == "0000" || Mv.empty()) { Result = 2; Note = TEXT("hamle-yok"); break; }
            const bool bI = Ignis->MakeMove(Mv), bF = Flame->MakeMove(Mv);
            if (!bI || !bF)
            {
                Result = 2;
                Note = FString::Printf(TEXT("uyusmazlik %s (%s oynadi) Ignis=%d Flame=%d"), UTF8_TO_TCHAR(Mv.c_str()), UTF8_TO_TCHAR(Mover.Name()), bI, bF);
                break;
            }
            const int SI = Ignis->GetGameState(), SF = Flame->GetGameState();
            if (SI != SF) { Result = 2; Note = FString::Printf(TEXT("durum-uyusmazligi I=%d F=%d"), SI, SF); break; }
            if (SI == 1) { Result = bIgnisMoves ? 1 : -1; Note = TEXT("mat"); break; }
            if (SI == 2) { Result = 0; Note = TEXT("pat"); break; }
            if (++Seen[FenKey(Ignis->GetFEN())] >= 3) { Result = 0; Note = TEXT("3-tekrar"); break; }
        }

        if (Result == 2) { ++Aborted; }
        else if (Result == 1) { Score[0] += 1; ++Wins[0]; }
        else if (Result == -1) { Score[1] += 1; ++Wins[1]; }
        else { Score[0] += 0.5; Score[1] += 0.5; ++Draws; }
        Out += FString::Printf(TEXT("oyun %d: beyaz=%s acilis=[%s] sonuc=%s (%s) ply=%d\n"), G, bIgnisWhite ? TEXT("Ignis") : TEXT("FlameBot"),
            UTF8_TO_TCHAR(Opening), Result == 1 ? TEXT("Ignis") : Result == -1 ? TEXT("FlameBot") : Result == 2 ? TEXT("IPTAL") : TEXT("beraberlik"), *Note, Ply);
    }

    Out += FString::Printf(TEXT("\nAYAR sure=%dms derinlik=%d oyun=%d\n"), TimeMs, Depth, Games);
    Out += FString::Printf(TEXT("Ignis: %d G / %d B / %d Y  skor=%.1f\n"), Wins[0], Draws, Wins[1], Score[0]);
    Out += FString::Printf(TEXT("FlameBot: %d G / %d B / %d Y  skor=%.1f\n"), Wins[1], Draws, Wins[0], Score[1]);
    Out += FString::Printf(TEXT("iptal=%d\n"), Aborted);
    for (int E = 0; E < 2; ++E)
    {
        Out += FString::Printf(TEXT("%s: ort=%.0fms en-uzun=%.0fms hamle=%d sure-asimi(>%dms)=%d\n"), E == 0 ? TEXT("Ignis") : TEXT("FlameBot"),
            MoveCount[E] ? TotalSec[E] * 1000.0 / MoveCount[E] : 0.0, MaxSec[E] * 1000.0, MoveCount[E], TimeMs + 150, Overshoot[E]);
    }
    Out += TEXT("BITTI\n");
    return Out;
}

FString FlameBackendDev::RunTraceGame(const FString& WhiteMoves, const FString& OutDir, int32 TimeMs, int32 Depth)
{
    // Kayitli ve kayitsiz iki ayri motor ayni oyunu oynar: kayit aramayi degistirmemeli.
    FIgnisBackend Traced, Plain;
    Traced.NewGame();
    Plain.NewGame();
    TArray<FString> White;
    WhiteMoves.ParseIntoArrayWS(White);
    FString Out, Line;
    int32 Same = 0, Total = 0;
    for (int32 i = 0; i < White.Num(); ++i)
    {
        std::string W = TCHAR_TO_UTF8(*White[i]);
        if (W == "?")
        {
            FIgnisBackend Helper;
            Helper.SetPosition(Traced.GetFEN());
            W = Helper.GetBestMove(60000, 5);
        }
        if (!Traced.MakeMove(W)) { Out += FString::Printf(TEXT("gecersiz beyaz hamle %d: %s\n"), i + 1, UTF8_TO_TCHAR(W.c_str())); break; }
        Plain.MakeMove(W);
        Line += FString(UTF8_TO_TCHAR(W.c_str())) + TEXT(" ");
        if (Traced.GetGameState() != 0) break;

        std::string Json;
        const double T0 = FPlatformTime::Seconds();
        const std::string B = Traced.GetBestMoveTraced(TimeMs, Depth, Json);
        const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
        const std::string P = Plain.GetBestMove(TimeMs, Depth);
        const bool bSame = B == P && Traced.LastNodes() == Plain.LastNodes();
        ++Total;
        Same += bSame ? 1 : 0;
        FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Json.c_str())), *(OutDir / FString::Printf(TEXT("ply%02d.json"), i * 2 + 2)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        Out += FString::Printf(TEXT("%d. %s %s  konum=%llu sure=%.0fms ayni=%d%s\n"), i + 1, UTF8_TO_TCHAR(W.c_str()), UTF8_TO_TCHAR(B.c_str()),
            (unsigned long long)Traced.LastNodes(), Ms, bSame ? 1 : 0, Traced.MakeMove(B) ? TEXT("") : TEXT(" GECERSIZ"));
        Plain.MakeMove(B);
        Line += FString(UTF8_TO_TCHAR(B.c_str())) + TEXT(" ");
        if (Traced.IsInCheck()) Out += TEXT("   (sah)\n");
        if (Traced.GetGameState() != 0) break;
    }
    Out += TEXT("oyun: ") + Line + TEXT("\n");
    Out += FString(TEXT("fen: ")) + UTF8_TO_TCHAR(Traced.GetFEN().c_str()) + TEXT("\n");
    Out += FString::Printf(TEXT("kayitli/kayitsiz ayni: %d/%d\n"), Same, Total);
    return Out;
}
