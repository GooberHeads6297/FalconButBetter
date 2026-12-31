#pragma once

#include <string>

namespace falcon {

// The version of the game whose files are being run ("26.3" or "26.4"): set once at start-up, read by what shader packs are told.
inline std::string& activeGameVersionName() {
    static std::string name = "26.4";
    return name;
}

}  // namespace falcon
