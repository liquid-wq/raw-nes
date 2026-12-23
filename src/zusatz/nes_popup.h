// Einblendung im Bild des NES. Die Umsetzung gehoert nicht zum oeffentlichen
// Quelltext; ohne sie wird nes_popup_leer.cpp gebaut und die Funktion fehlt.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nes_popup {

// Zugang zum laufenden Spiel. Stellen zaehlen ab dem Beginn des Snoop-Fensters.
struct Zugriff {
    std::function<std::vector<uint8_t>(uint32_t stelle, uint32_t laenge)> lesen;
    std::function<void(uint32_t stelle, const std::vector<uint8_t>& daten)> schreiben;
    std::function<bool()> spielLaeuft;          // eigener Kern aktiv, nicht im Menue
    std::function<void(const std::string&)> protokoll;
    std::function<int64_t()> jetzt;             // Millisekunden
    std::function<void(int)> warten;            // Millisekunden
};

bool verfuegbar();

// an() darf aus jedem Thread gerufen werden, alles andere aus dem Worker-Thread.
class Popup {
public:
    Popup();
    ~Popup();
    void an(bool ja);
    void neueVerbindung();                      // Bildrate neu messen
    void beginn(const Zugriff& z, int mapper, int64_t spielstart);
    void start(const std::string& oben, const std::string& unten);
    void zeigen(const std::string& oben, const std::string& unten, int bilder);
    void pflegen(bool spielAktiv);              // in jedem Durchlauf der Abfrage

private:
    struct Innen;
    std::unique_ptr<Innen> i_;
};

}  // namespace nes_popup