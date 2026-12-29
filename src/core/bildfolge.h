// Was fehlt vor dem naechsten Bild aus dem Bildpuffer des Kerns?
//  - fehlt: Bilder, die es gab, die aber nicht gelesen werden konnten.
//  - still: Bilder ohne NMI. Der Kern kopiert dann nichts, die Zeit laeuft
//    weiter (Ueberlast oder Bildschirm aus).
#pragma once

#include <algorithm>
#include <cstdint>

#include "bildtakt.h"

namespace rawnes {

// geladen: davor wurde ein Speicherstand geladen (speicherstand.h).
struct Vorher { int fehlt = 0, still = 0; bool geladen = false; };

class Bildfolge {
public:
    // Laenger steht kein Spiel nur wegen Ueberlast: wie fehlende Bilder.
    static constexpr int kStillMax = 120;

    // Bildnummer, gelesen zwischen den Uhrzeiten vor und nach (ms).
    void nummer(double vor, double nach, uint8_t gen) {
        const int n = takt_.fehlend(vor, nach, da_ ? (uint8_t)(gen - gen_) : 0);
        if (mitZeit_) {
            rest_ += n;
        } else {
            still_ += n;
            stillGesamt_ += n;
        }
        gen_ = gen;
        da_ = true;
    }
    // Kerne ab Stand 17 messen die Zeit zwischen den Bildern selbst; die Uhr
    // hier gilt dann nur noch fuer Bilder, die nicht gelesen werden konnten.
    void mitZeit(bool an) { mitZeit_ = an; }
    // Zaehler der Bilder, die der Kern ohne NMI erkannt hat, einmal je Abfrage.
    // Bewegt er sich, wartet das Spiel nicht auf den NMI: Laesst es ein Bild aus,
    // koennen sich die Werte darin geaendert haben, es zaehlt als fehlend.
    void ersatz(uint8_t zaehler) {
        laeuftWeiter_ = ersatzDa_ && zaehler != ersatz_;
        ersatz_ = zaehler;
        ersatzDa_ = true;
    }
    // Zeit seit dem vorigen Bild, vor jedem gueltigen Bild.
    void zeit(uint16_t einheiten) {
        const double ms = einheiten * 0.16384;
        if (ms > 16.0 && ms < 17.3) ntsc_ = std::min(ntsc_ + 1, 1000);
        if (ms > 19.3 && ms < 20.7) pal_ = std::min(pal_ + 1, 1000);
        const int n = std::max(0, (int)(ms / (pal_ > ntsc_ ? 19.997 : 16.639) + 0.5) - 1);
        (laeuftWeiter_ ? fehlt_ : still_) += n;
        stillGesamt_ += n;
        rest_ = std::max(0, rest_ - n);
    }
    void fehlen(long long n) {
        if (n > 0 && mitZeit_) { n += rest_; rest_ = 0; }
        fehlt_ += (int)std::min<long long>(std::max<long long>(n, 0), 1000000);
    }
    // Bezug zur Uhr verloren (lange Pause): neu messen.
    void ohneBezug() { takt_.neu(); da_ = false; }
    // Neustart: nichts von vorher zaehlt.
    void neu() { ohneBezug(); fehlt_ = still_ = rest_ = 0; }
    // Vor jedem gueltigen Bild einmal.
    Vorher naechstes() {
        Vorher v{fehlt_, still_};
        if (v.fehlt || v.still > kStillMax) { v.fehlt += v.still; v.still = 0; }
        fehlt_ = still_ = 0;
        return v;
    }
    long long stillGesamt() const { return stillGesamt_; }

private:
    Bildtakt takt_{60.0988, 50.0070};
    uint8_t gen_ = 0;
    bool da_ = false;
    int fehlt_ = 0, still_ = 0, rest_ = 0, ntsc_ = 0, pal_ = 0;
    bool mitZeit_ = false, laeuftWeiter_ = false, ersatzDa_ = false;
    uint8_t ersatz_ = 0;
    long long stillGesamt_ = 0;
};

}  // namespace rawnes
