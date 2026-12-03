#include "brand.h"

#include <atomic>
#include "launcher/checks.h"

namespace App::Brand {

namespace {
std::atomic<bool> g_mhxx{false};
}

void SetGame(u64 program_id) {
    g_mhxx = program_id == Launcher::Checks::MHXX_JPN;
}

void SetGameFile(const std::string& path) {
    if (!path.empty()) {
        SetGame(Launcher::Checks::CheckGame(path).program_id);
    }
}

bool IsMhxx() {
    return g_mhxx;
}

const char* Short() {
    return g_mhxx ? "MHXX" : "MH4U";
}

const char* Title() {
    return g_mhxx ? "Monster Hunter XX" : "Monster Hunter 4 Ultimate";
}

const char* AppName() {
    return g_mhxx ? "MHXX PC port" : "MH4U PC port";
}

}  // namespace App::Brand
