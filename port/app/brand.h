// The game the app is running, for what the player sees: MH4U, or MHXX (Monster Hunter XX,
// Japan), whose code library the same port runs (docs/MHXX.md). The launcher and the game's
// windows ask here instead of saying "MH4U" themselves.

#pragma once

#include <string>
#include "common/common_types.h"

namespace App::Brand {

/// The game from now on: by its program id (0 or unknown: MH4U).
void SetGame(u64 program_id);
/// The same, from a game file (its program id read the way the launcher checks it).
void SetGameFile(const std::string& path);

bool IsMhxx();
/// "MH4U" or "MHXX"
const char* Short();
/// "Monster Hunter 4 Ultimate" or "Monster Hunter XX"
const char* Title();
/// "MH4U PC port" or "MHXX PC port"
const char* AppName();

}  // namespace App::Brand
