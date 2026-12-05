# Quansh

Tactical board game for 1–4 players. Move your rings across the board, jump over your opponents' stones and turn them into your own colour. The first to build three unbroken lines of five of their stones wins – tactical sacrifices, blocking ahead and clever ring placement decide the game.

Play alone or with friends against computer opponents · German and English · Linux and Windows

**[Download Quansh 2.0](https://github.com/eiseneuter/quansh/releases/latest)** – AppImage for Linux, zip for Windows 10/11. No installation needed.

| | | |
|---|---|---|
| ![Player setup](screenshots/1.jpg) | ![Four-player game](screenshots/2.jpg) | ![Four-player game](screenshots/3.jpg) |

## The game

- **Computer opponents** that see through your tactics – fill any seat with a human or the AI.
- **Interactive tutorial** that explains the rules step by step on the board.
- **Undo** and optional markers for the possible moves of the selected ring.
- **Soundtrack:** electronic music by DICTVM.

Quansh is based on the game principles of *Yinsh* from the GIPF project.

## What's new in 2.0

Quansh 2.0 is a rewrite of the original Python/pygame game in C++17 with SDL3. The rules and the playing style of the computer opponents are unchanged – the AI's evaluation rules were carried over one to one and checked against the Python original on 2,885 positions without a single difference. It just answers without making you wait: about 3.5 ms per position instead of 1.5 s.

- Computer opponents move instantly instead of thinking for seconds; the AI calculates on a copy of the game in its own thread.
- Freely resizable window – the board is redrawn sharply at any size.
- Borderless fullscreen with F11 or Alt+Enter; Esc leaves it.
- Volume, language and fullscreen are remembered.
- One executable plus an `assets` folder – no Python, no DLLs.

**Bugs of the original that are fixed**

- Fast mode ("AI Battle" off) runs in the background instead of freezing the window, no longer gets stuck in the setup phase, and the right player gives up a ring when a line of five is formed.
- A player who cannot move any ring skips the turn instead of hanging the game; if nobody can move, the game ends.
- Clicks on options, language or volume no longer count as a click on the board.
- A new game discards a ring selection left over from the previous one; after the last ring no "ghost game" keeps running.
- Undo restores the complete state, including the AI's memory.
- Rings on the top and bottom nodes are no longer cut off at the window edge.

## Build

C++17, CMake and Ninja; SDL3, SDL3_image, SDL3_ttf and SDL3_mixer are included as source in `third_party/` and linked statically.

```bash
./build.sh linux      # native build
./build.sh appimage   # Linux build in an Ubuntu 20.04 container, packaged as AppImage
./build.sh windows    # Windows 64-bit via llvm-mingw
./build.sh test       # self-test, fuzzing and tutorial run without a window
```

Details, the AI comparison test against the Python original and the code layout are in [ENTWICKLUNG.md](ENTWICKLUNG.md) (German).

## Credits

Made by Eisen. Music: Eisen / DICTVM. Libraries: SDL3, SDL3_image, SDL3_ttf, SDL3_mixer (zlib licence).
