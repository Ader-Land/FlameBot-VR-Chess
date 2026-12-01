# FlameBot VR Chess

A room-scale chess game for the Meta Quest 3, built with Unreal Engine 5.7. The board is laid out on the floor (1 m squares), and you walk between the pieces, pick them up with your hands, carry them, and drop or throw them onto a square. You play against **FlameBot**, a chess engine written from scratch in C++ that runs entirely on the headset, or against a friend on the same Wi-Fi network with no server.

## Features

- **Room-scale board:** an 8 m x 8 m floor board with coordinate labels (A-H, 1-8) that face the player's side.
- **Hands-on interaction:** grab pieces with the grip button, carry them, release them onto a legal square. Optional physics throwing: the piece flies, remembers the first legal square it touches, then glides onto it.
- **Chalkboard UI:** move history, game status, menus and settings on an in-world blackboard. Buttons work by touching them or by pointing with a laser and pulling the trigger.
- **Full chess rules:** castling, en passant, promotion (with a choice of piece placed in front of the promotion square), check, checkmate, stalemate, threefold repetition, 50-move rule and insufficient material. Undo, new game as White or Black, and automatic save and resume.
- **FlameBot engine:** iterative-deepening minimax with alpha-beta pruning, a Zobrist-hashed transposition table, MVV-LVA move ordering and a material plus piece-square evaluation. Three difficulty levels (200 ms, 1 s and 3 s thinking time). The search runs on a background thread, so the game never stalls.
- **LAN multiplayer:** one headset hosts, the other finds the game automatically (or joins by IP address). The host is authoritative and only the move list is replicated. Players see each other's head, hands and the piece being held. Undo, rematch and draw need the opponent's consent.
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

3. Right-click `FlameBot.uproject`, choose **Generate Visual Studio project files**, and open the solution. Build the `FlameBotEditor | Win64 | Development` target, or just open the `.uproject` and let Unreal build the modules.

4. Open the map `/Game/Chess/Maps/ChessMap`.

To package for the headset, use Quest 3 / Android (ASTC) settings, then run the generated install script with USB debugging enabled on the headset.

## LAN multiplayer

1. On headset A: chalkboard, **New Game**, **Host game**, choose a color. The chalkboard shows the host's IP address.
2. On headset B (same Wi-Fi): **New Game**, **Join game**. The game appears in the list, or use **Enter IP** and the on-board keypad.
3. Port 7777 is used. Both headsets must run the same build.

## Project structure

```
Source/FlameBot/                 Game module (C++)
  ChessBoardActor.*              Board, pieces, rules, physics, replication
  ChessVRPawn.*                  Player: hands, locomotion, laser, avatar sync
  ChessChalkboard.*              In-world UI, menus, settings
  ChessNetSubsystem.*            LAN host / find / join
  ChessGameMode.*                Two-player limit, join / leave events
Plugins/FlameBotPlugin/          The chess engine (C++), usable on its own
  Private/Chess                  Rules, move validation, make-move
  Private/FlameBoth              Search and evaluation
  Private/BoardHash              Zobrist hashing, transposition table
  Private/FlameBot_API.*         Thread-safe C interface
  Public/FlameBotWrapper.*       Unreal-facing wrapper (async bot moves)
Content/Chess/                   Map, piece meshes, materials, sounds, room decor
Config/                          Project settings (OpenXR, Android, online subsystem)
```

The game and the engine only talk through UCI move strings (`e2e4`, `a7a8q`) and FEN positions.

## Engine correctness

The move generator was checked with perft against the six standard reference positions from the Chess Programming Wiki (depths up to 5) and matches all reference node counts. Testing also found and fixed four engine bugs: an en passant capture that exposed the king along a rank, a stale en passant right after a promotion, an empty move returned when every move loses to mate, and a mate score whose distance term had the wrong sign.

## Third-party components

- **Meta XR plugin (OculusXR):** Copyright Meta Platforms, Inc. and Epic Games, Inc. Subject to the Meta Platform Technologies SDK License Agreement and the Unreal Engine EULA. It is intentionally not part of this repository.
- **Unreal Engine:** subject to the Unreal Engine EULA.

No license has been chosen for the code in this repository yet, so all rights are reserved by the author until one is added.
