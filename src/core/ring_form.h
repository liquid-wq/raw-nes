// Aufbau des Bildpuffers im Kern und seine Einrichtung.
//   klein: 16 Abschnitte zu 256 Byte, bis 252 Adressen (alle Kerne mit Bildpuffer)
//   gross:  8 Abschnitte zu 512 Byte, bis 506 Adressen (Kerne ab Stand 17)
//
// Kerne ab Stand 17 erkennen den Bildanfang auch bei Spielen ohne NMI und
// legen zu jedem Bild die Zeit seit dem vorigen; klein sind es dann 250 Adressen.
//
// lesen(stelle, laenge) und schreiben(stelle, daten) werfen, wenn die
// Verbindung weg ist.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rawnes {

constexpr int kStandGross = 17;

constexpr uint32_t kRingSteuerung = 0x0820;    // schreiben: Bit 0 an, Bit 1 gross; lesen: Bildnummer
constexpr uint32_t kRingLaenge = 0x0821;       // Anzahl der Adressen
constexpr uint32_t kRingZustand = 0x0822;      // Bit 0 an, Bit 1 Kopie laeuft, Bit 2 gross
constexpr uint32_t kRingLaengeOben = 0x0826;   // Bit 8 der Anzahl, gilt mit dem naechsten Schreiben der Anzahl
constexpr uint32_t kRingErsatz = 0x0827;       // Bilder, die ohne NMI erkannt wurden
constexpr uint32_t kRingAdressen = 0x0C00;     // je 256 Eintraege: untere Bytes, dann obere
constexpr uint32_t kRingInhalt = 0x6000;

struct RingForm {
    bool gross = false;
    bool zeit = false;
    uint8_t bilder() const { return gross ? 8 : 16; }
    size_t hoechstens() const { return gross ? 506 : zeit ? 250 : 252; }
    uint32_t abschnitt(uint8_t f) const { return kRingInhalt + (gross ? (f % 8) * 512u : (f % 16) * 256u); }
};

// So viele Adressen passen mit diesem Kern in den Bildpuffer.
inline size_t ringPlatz(int stand) { return RingForm{stand >= kStandGross, stand >= kStandGross}.hoechstens(); }

inline RingForm ringForm(int stand, size_t adressen) {
    RingForm f{false, stand >= kStandGross};
    f.gross = f.zeit && adressen > f.hoechstens();
    return f;
}

// Adressen ab Position ab in die Liste schreiben. Der Bildpuffer darf dabei
// laufen, solange die Anzahl noch nicht erhoeht ist. false = kam nicht richtig an.
template <class Lesen, class Schreiben, class Adressen>
bool ringListeSchreiben(Lesen&& lesen, Schreiben&& schreiben, const Adressen& adressen, size_t ab) {
    for (size_t i = 0; i < adressen.size();) {
        const size_t stelle = ab + i, n = std::min(adressen.size() - i, 256 - (stelle & 255));
        std::vector<uint8_t> lo, hi;
        for (size_t k = 0; k < n; ++k, ++i) {
            const uint32_t a = adressen[i], e = a <= 0x07FF ? a : 0x2000 | (a & 0x1FFF);
            lo.push_back((uint8_t)e);
            hi.push_back((uint8_t)(e >> 8));
        }
        const uint32_t ziel = kRingAdressen + (uint32_t)(stelle >> 8) * 0x200 + (uint32_t)(stelle & 255);
        schreiben(ziel, lo);
        schreiben(ziel + 0x100, hi);
        // Waehrend der Kern kopiert, antwortet die Liste mit anderen Stellen.
        bool da = false;
        for (int v = 0; v < 4 && !da; ++v)
            da = lesen(ziel, (uint32_t)n) == lo && lesen(ziel + 0x100, (uint32_t)n) == hi;
        if (!da) return false;
    }
    return true;
}

template <class Schreiben>
void ringAnzahlSchreiben(Schreiben&& schreiben, RingForm form, size_t n) {
    if (form.gross) schreiben(kRingLaengeOben, std::vector<uint8_t>{(uint8_t)(n >> 8)});
    schreiben(kRingLaenge, std::vector<uint8_t>{(uint8_t)n});
}

template <class Lesen>
bool ringAnzahlStimmt(Lesen&& lesen, RingForm form, size_t n) {
    return lesen(kRingLaenge, 1) == std::vector<uint8_t>{(uint8_t)n} &&
           (!form.gross || lesen(kRingLaengeOben, 1) == std::vector<uint8_t>{(uint8_t)(n >> 8)});
}

// Richtet den Bildpuffer ein und schaltet ihn an. Ergebnis: Nummer des ersten
// Bilds, das er liefert, -1 = kam nicht richtig an (Bildpuffer ist aus).
template <class Lesen, class Schreiben, class Warten, class Adressen>
int ringStarten(Lesen&& lesen, Schreiben&& schreiben, Warten&& warten, RingForm form, const Adressen& adressen) {
    const uint8_t gross = form.gross ? 2 : 0;
    schreiben(kRingSteuerung, std::vector<uint8_t>{gross});
    warten(40);   // eine laufende Kopie ist danach fertig
    if (!ringListeSchreiben(lesen, schreiben, adressen, 0)) return -1;
    ringAnzahlSchreiben(schreiben, form, adressen.size());
    if (!ringAnzahlStimmt(lesen, form, adressen.size())) return -1;
    const std::vector<uint8_t> a = lesen(kRingSteuerung, 1), b = lesen(kRingSteuerung, 1);
    if (a.empty() || a != b) return -1;
    schreiben(kRingSteuerung, std::vector<uint8_t>{(uint8_t)(gross | 1)});
    for (int v = 0; v < 3; ++v) {
        const std::vector<uint8_t> z = lesen(kRingZustand, 1);
        if (!z.empty() && (z[0] & 0xFD) == (gross ? 5 : 1)) return a[0];
    }
    schreiben(kRingSteuerung, std::vector<uint8_t>{gross});
    return -1;
}

}  // namespace rawnes