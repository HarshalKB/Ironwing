// The few things that differ between Linux and Windows (networking is at the top of mp.cpp)
#pragma once
void platformStart();                                      // run from the game's own folder, wherever it was launched from
void platformError(const char* what, const char* detail);  // tell the player why the game cannot start
