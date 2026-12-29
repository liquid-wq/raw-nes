// Text "spielt gerade" aus dem Rich-Presence-Skript des Spiels, ausgewertet mit
// rcheevos.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ConditionEngine.h"

namespace rawnes {

class RichPresence {
public:
    // false = Skript fehlt oder ist nicht lesbar.
    bool laden(const std::string& skript);
    void leeren();
    bool aktiv() const { return rp_ != nullptr; }
    // Adressen, die das Skript immer liest (ohne Verweisziele).
    const std::set<uint32_t>& adressen() const { return adressen_; }

    void reset();
    // Je Bild einmal: Trefferzaehler und vorherige Werte des Skripts.
    void bild(const RamMap& ram);
    // Text zu diesem Bild. Was im Bild fehlt, holt nachlesen; ohne Ergebnis gibt
    // es keinen Text statt eines falschen.
    using Nachlesen = std::function<std::optional<uint8_t>(uint32_t adresse)>;
    std::string text(RamMap ram, const Nachlesen& nachlesen);

private:
    std::vector<std::max_align_t> puffer_;
    rc_richpresence_t* rp_ = nullptr;
    std::set<uint32_t> adressen_;
    std::set<uint32_t> fehlend_;   // im letzten Bild
};

// Kuerzt auf hoechstens max Bytes, ohne ein Zeichen zu zerschneiden.
std::string utf8Kuerzen(const std::string& s, size_t max);

} // namespace rawnes