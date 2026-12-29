// Zaehlt Bilder, in denen das Spiel keinen VBlank-Interrupt angenommen hat
// (Ueberlast). Der Bildzaehler im Kern steht dann, die Zeit laeuft weiter.
#pragma once
#include <algorithm>
#include <cstdint>

class Bildtakt {
public:
    // Bilder je Sekunde der Konsole, Vorgabe: Mega Drive.
    explicit Bildtakt(double ntsc = 59.9227, double pal = 49.7015) : ntsc_(1000.0 / ntsc), pal50_(1000.0 / pal) {}

    // Bezug neu setzen: nach Pausen, waehrend eines Popups, nach dem Einrichten.
    void neu() { an_ = false; }

    // vor/nach: Uhrzeit in ms vor und nach der Lesung, zuwachs: neue Laeufe seit
    // dem letzten Aufruf. Liefert die Zahl der ausgelassenen Bilder. Im Zweifel 0:
    // verspaetete Lesungen erzeugen keine.
    int fehlend(double vor, double nach, int zuwachs) {
        if (!an_) {
            an_ = true;
            start_ = fensterZeit_ = zuletzt_ = nach;
            laeufe_ = fenster_ = 0;
            rest_ = 0;
            return 0;
        }
        laeufe_ += zuwachs;
        fenster_ += zuwachs;
        const double dauer = nach - fensterZeit_;
        if (dauer >= 1000) {
            const double rate = fenster_ * 1000 / dauer;
            if (rate >= 57 && rate <= 62) {
                if (bild_ != ntsc_) { bild_ = ntsc_; an_ = false; }
            } else if (bild_ == 0 && rate >= 49 && rate <= 50.8) {
                if (++pal_ >= 2) { bild_ = pal50_; an_ = false; }
            }
            fensterZeit_ = nach;
            fenster_ = 0;
            if (!an_) return 0;
        }
        if (bild_ == 0) return 0;
        // Abstand zwischen Soll und Ist. rest_ ist sein kleinster Wert und folgt
        // langsam nach oben, damit ungenaue Uhren keine Bilder erfinden.
        rest_ = std::min(rest_ + (nach - zuletzt_) * 0.0002, (nach - start_) / bild_ - laeufe_);
        zuletzt_ = nach;
        const double zuviel = (vor - start_) / bild_ - laeufe_ - rest_;
        if (zuviel < 1.5) return 0;
        const int n = int(zuviel - 0.5);
        laeufe_ += n;
        return n;
    }

private:
    double ntsc_, pal50_;    // ms je Bild
    bool an_ = false;
    double bild_ = 0, start_ = 0, rest_ = 0, fensterZeit_ = 0, zuletzt_ = 0;
    long long laeufe_ = 0;
    int fenster_ = 0, pal_ = 0;
};
