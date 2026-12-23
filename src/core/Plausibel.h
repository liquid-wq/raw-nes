// Pruefung einer Abfrage, bevor sie ausgewertet wird -- Schutz gegen falsche
// Freischaltungen, wenn die Konsole ausgeschaltet oder das Spiel verlassen
// wird. Eigene Datei, damit RAW-NES und der Pruefstand denselben Code nutzen.
#pragma once

#include "ConditionEngine.h"

#include <deque>
#include <optional>
#include <string>
#include <vector>
#include <cstdint>

namespace rawnes {

// buildGelesen: Build-Kennung des Kerns in dieser Abfrage, -1 = nicht lesbar.
// buildErwartet: beim Start gelesene Kennung, -1 = unbekannt.
// Rueckgabe: leer = plausibel, sonst ein kurzer Grund fuers Log
// ("build ?", "build 0b", "FF", "00").
std::string unplausibelGrund(int buildGelesen, int buildErwartet, const RamMap& ram);

// Mapper-Einstellung des EverDrive (scfg[0..7] ab 0x1800020, sys_cfg.sv):
// true, wenn statt des Spiels das EverDrive-Menue laeuft. Nach "Exit Game" im
// Ingame-Menue bleibt der Kern geladen; das Menue laeuft darin als Mapper 255
// (everdrive.sv: map_rst = map_idx == 255 | !ct_unlock), der Mitleser steht
// still, die Build-Kennung antwortet aber weiter. Weniger als 8 Byte = unbekannt
// = false.
bool everDriveMenue(const std::vector<uint8_t>& cfg);

// Wie viele plausible Abfragen eine Abfrage abwarten muss, bevor sie
// ausgewertet wird. Faellt in dieser Zeit die Verbindung weg oder kommt eine
// unplausible Abfrage, werden alle wartenden verworfen. Gewaehlt mit einem
// Pruefstand, der aufgezeichnete Abfragen mit eingespielten Stoerungen auswertet.
constexpr int kAuswerteVerzoegerung = 3;

// Haelt plausible Abfragen zurueck, bis `verzoegerung` weitere plausible
// gefolgt sind; die Reihenfolge bleibt erhalten, es geht keine verloren.
class Abfragefilter {
public:
    explicit Abfragefilter(int verzoegerung = kAuswerteVerzoegerung) : k_(verzoegerung) {}
    // Neue plausible Abfrage; liefert die aelteste, die jetzt ausgewertet
    // werden darf (oder nichts, solange noch gewartet wird).
    std::optional<RamMap> weiter(const RamMap& ram);
    // Unplausible Abfrage, Verbindungsabbruch, Neustart: alles Wartende weg.
    void verwerfen() { warte_.clear(); }
    size_t wartend() const { return warte_.size(); }

private:
    int k_;
    std::deque<RamMap> warte_;
};

// Laeuft die Datei, die das EverDrive als gestartet nennt? datei: iNES-Datei,
// vektoren: NMI, Reset, IRQ des laufenden Spiels, je 2 Byte. mapper/prgShift:
// Einstellung des EverDrive, -1 = nicht lesbar.
// Die Reset-Adresse liest die Konsole beim Einschalten, die NMI-Adresse erst,
// wenn das Spiel sie braucht; bis dahin steht dort 00 00. Dann entscheiden
// Reset-Adresse, Mapper und PRG-Groesse, die alle sofort feststehen.
bool dateiLaeuft(const std::vector<uint8_t>& datei, const std::vector<uint8_t>& vektoren, int mapper, int prgShift);

// Datei und laufendes Spiel passen nicht zusammen: hoechstens viermal pruefen,
// bevor nach der Datei gefragt wird.
inline bool nochmalErkennen(bool dateiPasstNicht, bool gefunden, int versuche) {
    return dateiPasstNicht && !gefunden && versuche < 4;
}

}  // namespace rawnes
