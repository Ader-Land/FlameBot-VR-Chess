# 64 Adım (FlameBot VR Chess)

A room-scale chess game for the Meta Quest 3, built with Unreal Engine 5.7. The board is laid out on the floor (1 m squares), and you walk between the pieces, pick them up with your hands, carry them, and drop or throw them onto a square. You play against one of two chess engines that run entirely on the headset (**Ignis** or **FlameBot**), or against a friend on the same Wi-Fi network with no server. A PC can also host the match as a referee and broadcast screen.

"64 Adım" is Turkish for "64 steps". The in-game text is in Turkish.

## Features

- **Room-scale board:** an 8 m x 8 m floor board with coordinate labels (A-H, 1-8) that face the player's side.
- **Hands-on interaction:** grab pieces with the grip button, carry them, release them onto a legal square. Optional physics throwing: the piece flies, remembers the first legal square it touches, then glides onto it.
- **Chalkboard UI:** player plates, move history, game status, menus and settings on an in-world blackboard. Buttons work by touching them or by pointing with a laser and pulling the trigger.
- **Full chess rules:** castling, en passant, promotion (with a choice of piece placed in front of the promotion square), check, checkmate, stalemate, threefold repetition, 50-move rule and insufficient material. Undo, new game as White or Black, and automatic save and resume.
- **Two engines:** choose the bot in the settings (*Bot motoru*). Both searches run on a background thread, so the game never stalls.
  - **Ignis** (default): bitboards with magic move tables, iterative-deepening alpha-beta with a transposition table and move ordering.
  - **FlameBot:** iterative-deepening minimax with alpha-beta pruning, a Zobrist-hashed transposition table, MVV-LVA move ordering and a material plus piece-square evaluation.
- **Three difficulty levels:** thinking time and depth are limited together (200 ms / 3 plies, 1 s / 6 plies, 3 s / no practical depth limit).
- **LAN multiplayer:** one headset hosts, the other finds the game automatically (or joins by IP address). The host is authoritative; each device rebuilds the board from the replicated move list. Players see each other's head, hands and the piece being held. Undo, rematch and draw need the opponent's consent.
- **Broadcast mode:** a PC hosts the game for two headsets and shows the board, player names, score, move history and a chess clock. The referee controls the match from the keyboard and approves undo, draw and resign requests.
- **Comfort options:** smooth walking or teleport, snap or smooth turning, adjustable vignette, haptics.
- **Desktop test mode:** when no headset is detected the game runs with a top-down camera and mouse input (Tab switches between the board and chalkboard views, N starts a new game, U undoes).

## Controls (Quest 3)

| Action | Input |
|---|---|
| Walk / aim teleport | Left thumbstick |
| Snap or smooth turn | Right thumbstick |
| Pick up and release a piece | Grip |
| Press a chalkboard button or choose a promotion piece from a distance | Laser + trigger |
| Press a chalkboard button up close | Touch it with the controller |
| Undo | Left Y |

### Referee keys (PC, broadcast mode)

| Key | Action |
|---|---|
| N / R | New game / rematch with colors swapped |
| U | Take back one move |
| K / X | Accept / decline a player's request |
| Space | Start or pause the clock |
| Up, Down / Right, Left | Base time / increment |
| 1, 2 / 3, 4 | White / Black clock: minus or plus one minute |
| M | Referee menu (player names, score) |
| Tab / H | Switch view / hide the overlay |

## Requirements

- Unreal Engine 5.7
- Visual Studio 2022 or newer with the "Game development with C++" workload
- For headset builds: Android SDK, NDK r27 and JDK 17 (the standard Unreal Android setup)
- A Meta Quest 3 (a second one for multiplayer)

## Setup

The Meta XR plugin is **not included** in this repository because its license does not allow public redistribution (see [Third-party components](#third-party-components)). You need to add it from your own Unreal Engine installation:

1. Copy the plugin folder from your engine into this project:

   ```powershell
   robocopy "C:\Program Files\Epic Games\UE_5.7\Engine\Plugins\Marketplace\MetaXR" "Plugins\MetaXR" /E /XD Binaries Intermediate
   ```

   (If your engine does not ship it, install **Meta XR** from Fab and copy it from there. The project was developed with plugin version 1.205.0.)

2. Apply a small compiler fix. With recent MSVC versions the `INFINITY` macro triggers warning C4756, which is treated as an error. In both files below, add `#include <limits>` at the top and replace `INFINITY` with `std::numeric_limits<float>::infinity()`:

   - `Plugins/MetaXR/Source/OculusXRHMD/Private/OculusXRHMD_Layer.cpp` (`MotionVectorDepthNear = INFINITY;`)
   - `Plugins/MetaXR/Source/OculusXRHMD/Private/OpenXR/OculusXRSpaceWarp.cpp` (`nearZ = INFINITY;`)

3. Optional, for broadcast PCs with an old CPU where `mrutilitykitshared.dll` cannot load: in `Plugins/MetaXR/Source/MRUtilityKit/Private/MRUtilityKitSubsystem.cpp`, add `if (!MRUKShared::GetInstance()) { return; }` in `Initialize` (after the library is loaded) and at the start of `Tick`. The game does not use scene data.

4. Right-click `FlameBot.uproject`, choose **Generate Visual Studio project files**, and open the solution. Build the `FlameBotEditor | Win64 | Development` target, or just open the `.uproject` and let Unreal build the modules.

5. Open the map `/Game/Chess/Maps/ChessMap`.

To package for the headset, use Quest 3 / Android (ASTC) settings, then run the generated install script with USB debugging enabled on the headset.

## LAN multiplayer

1. On headset A: chalkboard, **New game** (*Yeni oyun*), **Host game** (*Oyun kur*), choose a color. The chalkboard shows the host's IP address.
2. On headset B (same Wi-Fi): **New game**, **Join game** (*Oyuna katıl*). The game appears in the list, or use **Enter IP** (*IP gir*) and the on-board keypad.
3. Port 7777 is used. All devices must run the same build.

### Broadcast mode

Start the packaged Windows build with `-Broadcast`:

```powershell
.\FlameBot.exe -Broadcast
```

The PC hosts but does not play. Both headsets use **Join game**: the first one gets White, the second one Black.

## Project structure

```
Source/FlameBot/                 Game module (C++)
  ChessBoardActor.*              Board, pieces, rules, physics, replication
  ChessVRPawn.*                  Player: hands, locomotion, laser, avatar sync
  ChessChalkboard.*              In-world UI, menus, settings
  ChessNetSubsystem.*            LAN host / find / join
  ChessGameMode.*                Player limit, seats, join / leave events
  ChessBroadcastHUD.*            Broadcast camera framing and referee menu
  SChessBroadcastOverlay.*       Broadcast overlay (Slate)
  ChessUiStyle.h                 Shared UI colors
  ChessDemoDirector.*            Scripted video capture (only with -ChessDemo=)
  ChessBrainStage.*              Search visualization for the videos
Plugins/FlameBotPlugin/          The chess engines (C++), usable on their own
  Private/Backend                Common engine interface, FlameBot and Ignis adapters, dev tests
  Private/Ignis                  Ignis engine, patched copy (see UPSTREAM.txt)
  Private/Chess                  Rules, move validation, make-move
  Private/FlameBoth              FlameBot search and evaluation
  Private/BoardHash              Zobrist hashing, transposition table
  Private/FlameBot_API.*         Thread-safe C interface
  Public/FlameBotWrapper.*       Unreal-facing wrapper (async bot moves)
Content/Chess/                   Map, piece meshes, materials, UI, sounds, room decor
Content/UI/Fonts/                 IBM Plex Sans Condensed (broadcast overlay)
Config/                          Project settings (OpenXR, Android, online subsystem)
```

The game and the engines only talk through UCI move strings (`e2e4`, `a7a8q`) and FEN positions.

## Engine correctness

- **Perft:** both move generators match all reference node counts for the six standard positions from the Chess Programming Wiki (each FlameBot promotion is counted as four moves, because its generator lists it once).
- **Cross-check:** in 1,000 random games (about 188,000 plies) the two engines agreed on every legal move list, game state and position.
- **Bugs found and fixed in FlameBot:** an en passant capture that exposed the king along a rank, a stale en passant right after a promotion, an empty move returned when every move loses to mate, a mate score whose distance term had the wrong sign, and castling rights lost on any rook move along the a or h file.
- **Fixed in the Ignis copy:** mate scores now prefer the nearest mate.

## Playing strength

Ignis played 120 games against Stockfish 19 with limited strength (`UCI_Elo`), at 1 second per move on a PC:

| Stockfish level | Wins | Draws | Losses |
|---|---|---|---|
| 1500 | 35 | 0 | 5 |
| 1800 | 20 | 5 | 15 |
| 2100 | 17 | 5 | 18 |

This gives an estimate of about **1950 Elo** (95% interval 1850-2050) on Stockfish's scale. It is not comparable with human ratings, and the in-game levels have lower limits and were not measured.

## Third-party components

- **Meta XR plugin (OculusXR):** Copyright Meta Platforms, Inc. and Epic Games, Inc. Subject to the Meta Platform Technologies SDK License Agreement and the Unreal Engine EULA. It is intentionally not part of this repository.
- **Ignis:** by [superroket169](https://github.com/superroket169/Ignis), included as a patched copy with the author's permission. All rights remain with its author. The changes are listed in `Private/Ignis/UPSTREAM.txt`.
- **IBM Plex Sans Condensed:** SIL Open Font License 1.1, see `Content/UI/Fonts/OFL.txt`.
- **Unreal Engine:** subject to the Unreal Engine EULA.

No license has been chosen for the code in this repository yet, so all rights are reserved by the respective authors until one is added.
