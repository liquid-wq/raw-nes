#include "Plausibel.h"

#include <cstdio>

namespace rawnes {

std::string unplausibelGrund(int buildGelesen, int buildErwartet, const RamMap& ram) {
    // a) Laeuft unser Kern noch? Die Build-Kennung muss lesbar sein und
    //    der beim Start gelesenen entsprechen.
    if (buildGelesen < 0) return "build ?";
    if (buildErwartet >= 0 && buildGelesen != buildErwartet) {
        char t[16];
        std::snprintf(t, sizeof(t), "build %02x", (unsigned)buildGelesen & 0xFF);
        return t;
    }
    // b) Alle Werte gleichzeitig FF oder 00: Leerlauf des Busses, kein
    //    Spielzustand (erst ab 4 Adressen aussagekraeftig).
    if (ram.size() >= 4) {
        bool alleFF = true, alle00 = true;
        for (const auto& kv : ram) {
            if (kv.second != 0xFF) alleFF = false;
            if (kv.second != 0x00) alle00 = false;
        }
        if (alleFF) return "FF";
        if (alle00) return "00";
    }
    return std::string();
}

bool everDriveMenue(const std::vector<uint8_t>& cfg) {
    if (cfg.size() < 8) return false;
    const int mapIdx = cfg[0] | ((cfg[2] >> 4) << 8);
    const bool unlock = (cfg[7] & 0x80) != 0;   // ctrl Bit 7 = ct_unlock
    return mapIdx == 255 || !unlock;
}

std::optional<RamMap> Abfragefilter::weiter(const RamMap& ram) {
    warte_.push_back(ram);
    if ((int)warte_.size() <= k_) return std::nullopt;
    RamMap frei = std::move(warte_.front());
    warte_.pop_front();
    return frei;
}

bool dateiLaeuft(const std::vector<uint8_t>& datei, const std::vector<uint8_t>& vektoren, int mapper, int prgShift) {
    if (datei.size() < 16 || vektoren.size() < 4) return false;
    const size_t start = 16 + ((datei[6] & 0x04) ? 512 : 0);
    const size_t prg = (size_t)datei[4] * 16384;
    const bool nmiFehlt = vektoren[0] == 0 && vektoren[1] == 0;
    const bool resetDa = vektoren[2] != 0 || vektoren[3] != 0;
    // Mapper, die den ganzen Bereich $8000-$FFFF umschalten (AxROM, Color
    // Dreams ...), zeigen die Adressen oft aus einem anderen als dem letzten
    // Bereich: jeden 8-KB-Bereich pruefen.
    bool beide = false, reset = false;
    for (size_t ende = 8192; ende <= prg && start + ende <= datei.size(); ende += 8192) {
        const uint8_t* v = &datei[start + ende - 6];
        const bool r = v[2] == vektoren[2] && v[3] == vektoren[3];
        reset = reset || r;
        beide = beide || (r && v[0] == vektoren[0] && v[1] == vektoren[1]);
    }
    if (beide) return true;
    if (!nmiFehlt || !resetDa || !reset || mapper < 0 || prgShift < 0) return false;
    int m = (datei[6] >> 4) | (datei[7] & 0xF0);
    if ((datei[7] & 0x0C) == 0x08) m |= (datei[8] & 0x0F) << 8;   // NES 2.0
    int shift = 0;
    while (((size_t)8192 << shift) < prg) ++shift;
    return m == mapper && shift == prgShift;
}

}  // namespace rawnes
