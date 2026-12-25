# PilotAssist 0.1: what was changed

This is a modified version of GeneralsGameCode by TheSuperHackers (commit 30b07f5),
which is based on the source code that Electronic Arts released. It is not the
original program. Changed in December 2026.

PilotAssist adds one attack order for many targets to Zero Hour: the player marks
targets, the game works out the missiles for each one and shares them between the
selected jets.

Licence: GNU GPL version 3 or later with the additional terms of Electronic Arts,
see LICENSE.md.

## Build

Visual Studio 2022 with C++ and CMake, in an x86 developer prompt:

    cmake --preset win32 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
    cmake --build build/win32 --config Release --target z_generals

The result is build/win32/GeneralsMD/Release/generalszh.exe, shipped as "Generals - PilotAssist.exe".
PilotAssist.big holds the icon: PilotAssist/make_big.py packs SNSplitStrike.tga and
SplitStrikeImages.ini into it.

The setup program is one C# file, PilotAssist/setup/Setup.cs. It is compiled with the csc.exe that is
part of Windows, with the header picture (resource name `header`) and the files of the player package
(resource names `files/NAME`) embedded in it.

## Changed files

     Core/GameEngine/Include/Common/MessageStream.h                                     |    2 +
     Core/GameEngine/Include/GameClient/ControlBar.h                                    |   12 +
     Core/GameEngine/Source/Common/MessageStream.cpp                                    |    2 +
     Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBar.cpp                    |    9 +
     Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarCommand.cpp             |   64 ++++
     Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarCommandProcessing.cpp   |    6 +
     Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarMultiSelect.cpp         |    3 +
     Core/GameEngine/Source/GameClient/GUI/GUICallbacks/ControlBarPopupDescription.cpp  |   15 +-
     Core/GameEngine/Source/GameClient/MessageStream/MetaEvent.cpp                      |   12 +
     Core/GameEngine/Source/GameLogic/System/GameLogicDispatch.cpp                      |   14 +
     GeneralsMD/Code/GameEngine/CMakeLists.txt                                          |    4 +
     GeneralsMD/Code/GameEngine/Include/GameClient/SplitStrikeUI.h                      |   47 +++
     GeneralsMD/Code/GameEngine/Include/GameLogic/Module/JetAIUpdate.h                  |   27 ++
     GeneralsMD/Code/GameEngine/Include/GameLogic/SplitStrike.h                         |   72 ++++
     GeneralsMD/Code/GameEngine/Source/Common/GameEngine.cpp                            |    3 +
     GeneralsMD/Code/GameEngine/Source/GameClient/Drawable.cpp                          |    9 +-
     GeneralsMD/Code/GameEngine/Source/GameClient/GameClient.cpp                        |    2 +
     GeneralsMD/Code/GameEngine/Source/GameClient/InGameUI.cpp                          |   16 +
     GeneralsMD/Code/GameEngine/Source/GameClient/SplitStrikeTranslator.cpp             | 1110 ++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
     GeneralsMD/Code/GameEngine/Source/GameLogic/AI/SplitStrike.cpp                     |  246 +++++++++++++
     GeneralsMD/Code/GameEngine/Source/GameLogic/Object/Update/AIUpdate/JetAIUpdate.cpp |  115 ++++++
     GeneralsMD/Code/Main/WinMain.cpp                                                   |    2 +-
     22 files changed, 1789 insertions(+), 3 deletions(-)
