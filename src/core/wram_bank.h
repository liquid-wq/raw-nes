// Modulspeicher ($6000-$7FFF) mit mehreren Baenken (Kerne ab Stand 18).
//
// Der Kern spiegelt nur eine Bank. Er meldet, sobald das Spiel auf eine andere
// zugreift. Ab dann ist nicht mehr sicher, was dort steht: Werte aus diesem
// Bereich gelten als nicht gelesen, und was sie braucht, loest nicht aus.
#pragma once

#include <cstdint>
#include <vector>

#include "ring_leser.h"

namespace rawnes {

constexpr uint32_t kBankStelle = 0x0828;   // Bit 0 = mehrere Baenke benutzt
constexpr int kStandBank = 18;

class Bankwache {
public:
    // Aeltere Kerne melden nichts: Dort entscheidet die Groesse des Modulspeichers
    // (oberes Halbbyte im zweiten Byte der Konfiguration, 128 Byte << n).
    void start(int stand, uint8_t konfiguration) {
        an_ = stand >= kStandBank;
        mehrere_ = !an_ && (konfiguration >> 4) >= 7;
    }
    // Nach der Bildnummer lesen, vor den Bildern. false = Abfrage wiederholen.
    template <class Lesen>
    bool abfragen(Lesen&& lesen) {
        if (!an_ || mehrere_) return true;
        std::vector<uint8_t> b;
        if (!ruhigLesen(lesen, kBankStelle, 1, {}, b)) return false;
        mehrere_ = b[0] & 1;
        return true;
    }
    bool mehrere() const { return mehrere_; }
    void neustart() { if (an_) mehrere_ = false; }
    template <class Ram>
    void entfernen(Ram& ram) const {
        if (mehrere_) ab(ram, 0x6000, 0);
    }

private:
    template <class Ram>
    static auto ab(Ram& ram, uint32_t a, int) -> decltype(ram.entfernenAb(a)) { ram.entfernenAb(a); }
    template <class Ram>
    static void ab(Ram& ram, uint32_t a, long) { ram.erase(ram.lower_bound(a), ram.end()); }
    bool an_ = false, mehrere_ = false;
};

}  // namespace rawnes
