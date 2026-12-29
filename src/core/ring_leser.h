// Sicheres Lesen aus dem Fenster des RAW-NES-Kerns.
//
// Die Leitung zum EverDrive hat keine eigene Pruefsumme. Jeder Wert zaehlt
// deshalb erst, wenn zwei Lesungen nacheinander dasselbe ergeben. Ein
// Abschnitt des Bildpuffers steht 15 Bilder lang still, dort muessen beide
// Lesungen vollstaendig gleich sein.
//
// lesen(stelle, laenge) liefert std::vector<uint8_t> und wirft, wenn die
// Verbindung weg ist.
#pragma once

#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace rawnes {

constexpr int kLeseVersuche = 5;

// Die Bildnummer hat 8 Bit und beginnt nach gut 4 s von vorn. Liegt die letzte
// Abfrage laenger zurueck, sagt der Abstand der Nummern nichts mehr.
constexpr long long kRingPauseMs = 3000;

// Bildnummer des Kerns: erst drei zueinander passende Lesungen gelten. Geliefert
// wird die erste davon, kein noch laufender Abschnitt gilt so als fertig.
// letzte = Stand der Abfrage davor: Rueckwaerts laeuft die Nummer nie, ein bis
// zwei Bilder darunter ist eine falsche erste Lesung und heisst "nichts Neues".
// -1 = kein sicherer Stand.
template <class Lesen>
int ringNummerLesen(Lesen&& lesen, uint32_t stelle, uint8_t letzte) {
    int davor = -1, erste = -1, passend = 0;
    for (int v = 0; v < 2 * kLeseVersuche; ++v) {
        const std::vector<uint8_t> b = lesen(stelle, 1);
        const int jetzt = b.empty() ? -1 : b[0];
        const bool passt = davor >= 0 && jetzt >= 0 && (uint8_t)(jetzt - davor) <= 1;
        passend = passt ? passend + 1 : 0;
        if (!passt) erste = jetzt;
        if (passend == 2) return (uint8_t)(letzte - erste) <= 2 ? letzte : erste;
        davor = jetzt;
    }
    return -1;
}

// Mehr als 200 Bilder je Sekunde gibt es nicht: So ein Sprung ist falsch gelesen.
inline bool ringNummerMoeglich(uint8_t neu, long long ms) { return neu * 5 <= ms + 20; }

enum class BildLage {
    Gut,
    Weg,        // schon ueberschrieben oder noch nicht fertig
    Gestoert,   // keine zwei gleichen Lesungen
};

// Ein Abschnitt: f, A5, Werte, 5A, f. laengen: moegliche Anzahl der Werte,
// die groesste zuerst (die Liste kann waehrend des Spiels wachsen). zeit: Kerne
// ab Stand 17 legen die Zeit seit dem vorigen Bild dahinter, sonst nullptr.
template <class Lesen>
BildLage ringBildLesen(Lesen&& lesen, uint32_t stelle, uint8_t f, std::initializer_list<uint32_t> laengen,
                       std::vector<uint8_t>& werte, uint16_t* zeit = nullptr) {
    const uint32_t lang = *laengen.begin(), alles = lang + (zeit ? 6 : 4);
    std::vector<uint8_t> a = lesen(stelle, alles);
    for (int v = 1; v < kLeseVersuche; ++v) {
        std::vector<uint8_t> b = lesen(stelle, alles);
        if (a != b || a.size() != alles) {
            a = std::move(b);
            continue;
        }
        if (a[0] != f || a[1] != 0xA5) return BildLage::Weg;
        for (uint32_t n : laengen) {
            if (n == 0 || n > lang || a[n + 2] != 0x5A || a[n + 3] != f) continue;
            werte.assign(a.begin() + 2, a.begin() + 2 + n);
            if (zeit) *zeit = (uint16_t)(a[n + 4] | a[n + 5] << 8);
            return BildLage::Gut;
        }
        return BildLage::Weg;
    }
    return BildLage::Gestoert;
}

// Laufende Speicherstellen: Was sich gegen letzte geaendert hat, muss in zwei
// Lesungen nacheinander gleich sein. letzte leer = alles pruefen. false = kein
// verlaesslicher Stand, die Abfrage zaehlt nicht.
template <class Lesen>
bool ruhigLesen(Lesen&& lesen, uint32_t stelle, uint32_t laenge, const std::vector<uint8_t>& letzte,
                std::vector<uint8_t>& aus) {
    std::vector<uint8_t> a = lesen(stelle, laenge);
    if (a.size() != laenge) return false;
    std::vector<bool> fest(laenge, false);
    uint32_t offen = laenge;
    if (letzte.size() == laenge)
        for (uint32_t i = 0; i < laenge; ++i)
            if (a[i] == letzte[i]) { fest[i] = true; --offen; }
    aus = a;
    for (int v = 1; offen && v < kLeseVersuche; ++v) {
        std::vector<uint8_t> b = lesen(stelle, laenge);
        if (b.size() != laenge) return false;
        for (uint32_t i = 0; i < laenge; ++i)
            if (!fest[i] && a[i] == b[i]) { aus[i] = b[i]; fest[i] = true; --offen; }
        a = std::move(b);
    }
    return offen == 0;
}

}  // namespace rawnes
