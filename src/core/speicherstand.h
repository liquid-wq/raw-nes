// Speicherstaende des EverDrive erkennen (Kerne ab Stand 16).
//
// Der Kern vergleicht den Arbeitsspeicher vor und nach der Savestate-Routine:
// Nur wenn wirklich ein anderer Stand geladen wurde, zaehlt sein Ladezaehler
// weiter. Speichern und blosses Oeffnen des Menues aendern nichts. Nach dem
// Laden beginnt die Auswertung neu, und zwar genau ab dem ersten Bild danach.
#pragma once

#include <cstdint>
#include <vector>

#include "ring_leser.h"

namespace rawnes {

constexpr uint32_t kStandKennung = 0x0818;   // "RN", Stand, Stand invertiert
constexpr uint32_t kLadeStelle = 0x0823;     // Ladezaehler, erstes Bild danach, Lauf der Routine
constexpr int kStandLaden = 16;

// Stand des Kerns, 0 = aelter als 16 oder nicht sicher gelesen.
template <class Lesen>
int kernStandLesen(Lesen&& lesen) {
    std::vector<uint8_t> k;
    if (!ruhigLesen(lesen, kStandKennung, 4, {}, k)) return 0;
    return k[0] == 'R' && k[1] == 'N' && k[2] >= kStandLaden && k[3] == (uint8_t)~k[2] ? k[2] : 0;
}

class Ladewache {
public:
    // Zu Beginn der Ueberwachung. Aeltere Kerne: alles Weitere bleibt ohne Wirkung.
    template <class Lesen>
    void start(Lesen&& lesen) {
        *this = Ladewache();
        an_ = kernStandLesen(lesen) >= kStandLaden;
    }
    bool an() const { return an_; }

    // Nach der Bildnummer lesen, vor den Bildern: so ist jedes Laden bekannt, das
    // vor einem dieser Bilder lag. false = kein sicherer Stand, Abfrage wiederholen.
    template <class Lesen>
    bool abfragen(Lesen&& lesen) {
        if (!an_) return true;
        std::vector<uint8_t> b;
        if (!ruhigLesen(lesen, kLadeStelle, 3, {}, b)) return false;
        pause_ = (b[2] & 1) || (da_ && b[2] != lauf_);
        if (da_ && b[0] != zaehler_) {
            mehrere_ = offen_ || (uint8_t)(b[0] - zaehler_) != 1;
            offen_ = true;
            bild_ = b[1];
        }
        zaehler_ = b[0];
        lauf_ = b[2];
        da_ = true;
        return true;
    }

    // Savestate-Routine laeuft oder lief seit der Abfrage davor: Das Spiel stand,
    // die Uhr lief weiter.
    bool pause() const { return pause_; }

    // Vor jedem Bild. false = Bild liegt zwischen zwei Ladevorgaengen, auslassen.
    bool bild(uint8_t f) {
        if (!offen_) return true;
        if ((uint8_t)(f - bild_) >= 128) return !mehrere_;
        uebernehmen();
        return true;
    }
    // Bilder wurden uebersprungen oder einzeln gelesen: Laden gilt ab jetzt.
    void uebernehmen() {
        if (offen_) merken_ = true;
        offen_ = mehrere_ = false;
    }
    // Einmal je gueltigem Bild: true = davor wurde geladen.
    bool nimm() {
        const bool m = merken_;
        merken_ = false;
        return m;
    }
    // Ein Bild mit diesem Vermerk wurde verworfen, bevor es ausgewertet war.
    void zurueck(bool geladen) { merken_ = merken_ || geladen; }
    // Spielneustart: nichts von vorher zaehlt.
    void neu() { offen_ = mehrere_ = merken_ = false; }

private:
    bool an_ = false, da_ = false, offen_ = false, mehrere_ = false, merken_ = false, pause_ = false;
    uint8_t zaehler_ = 0, bild_ = 0, lauf_ = 0;
};

}  // namespace rawnes
