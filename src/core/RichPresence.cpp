#include "RichPresence.h"

namespace rawnes {

namespace {

struct Zugriff {
    const RamMap* ram;
    std::set<uint32_t>* fehlend;
};

uint32_t RC_CCONV Lesen(uint32_t adresse, uint32_t bytes, void* ud) {
    auto* z = static_cast<Zugriff*>(ud);
    uint32_t wert = 0;
    for (uint32_t i = 0; i < bytes; ++i) {
        const uint32_t a = adresse + i;
        if (a > 0xFFFF) continue;
        const uint32_t phys = raByteToPhys(a);
        const auto it = z->ram->find(phys);
        if (it != z->ram->end()) wert |= (uint32_t)it->second << (8 * i);
        else z->fehlend->insert(phys);
    }
    return wert;
}

} // namespace

bool RichPresence::laden(const std::string& skript) {
    leeren();
    if (skript.find_first_not_of(" \t\r\n") == std::string::npos) return false;
    const int n = rc_richpresence_size(skript.c_str());
    if (n < 0) return false;
    puffer_.assign((size_t)n / sizeof(std::max_align_t) + 1, std::max_align_t{});
    rp_ = rc_parse_richpresence(puffer_.data(), skript.c_str(), nullptr, 0);
    if (!rp_) return false;
    const RamMap leer;
    Zugriff z{&leer, &adressen_};
    char t[256];
    rc_evaluate_richpresence(rp_, t, sizeof(t), &Lesen, &z, nullptr);
    // Frisch einlesen: der Durchgang oben hat nur die Adressen gesammelt.
    puffer_.assign(puffer_.size(), std::max_align_t{});
    rp_ = rc_parse_richpresence(puffer_.data(), skript.c_str(), nullptr, 0);
    fehlend_ = adressen_;   // noch kein Bild gesehen
    return rp_ != nullptr;
}

void RichPresence::leeren() {
    rp_ = nullptr;
    puffer_.clear();
    adressen_.clear();
    fehlend_.clear();
}

void RichPresence::reset() {
    if (rp_) rc_reset_richpresence(rp_);
}

void RichPresence::bild(const RamMap& ram) {
    if (!rp_) return;
    fehlend_.clear();
    Zugriff z{&ram, &fehlend_};
    rc_update_richpresence(rp_, &Lesen, &z, nullptr);
}

std::string RichPresence::text(RamMap ram, const Nachlesen& nachlesen) {
    if (!rp_) return {};
    // Verweise fuehren Schritt fuer Schritt zu weiteren Adressen.
    for (int schritt = 0; !fehlend_.empty(); ++schritt) {
        if (schritt == 6) return {};
        for (uint32_t a : fehlend_) {
            const auto w = nachlesen(a);
            if (!w) return {};
            ram[a] = *w;
        }
        bild(ram);
    }
    char t[256] = {};
    Zugriff z{&ram, &fehlend_};
    rc_get_richpresence_display_string(rp_, t, sizeof(t), &Lesen, &z, nullptr);
    return t;
}
std::string utf8Kuerzen(const std::string& s, size_t max) {
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) --n;
    return s.substr(0, n);
}

} // namespace rawnes
