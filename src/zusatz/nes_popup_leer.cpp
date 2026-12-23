// Platzhalter: ohne die Umsetzung gibt es keine Einblendung im NES-Bild.
#include "nes_popup.h"

namespace nes_popup {

struct Popup::Innen {};

bool verfuegbar() { return false; }
Popup::Popup() {}
Popup::~Popup() = default;
void Popup::an(bool) {}
void Popup::neueVerbindung() {}
void Popup::beginn(const Zugriff&, int, int64_t) {}
void Popup::start(const std::string&, const std::string&) {}
void Popup::zeigen(const std::string&, const std::string&, int) {}
void Popup::pflegen(bool) {}

}  // namespace nes_popup