// FPGA-Mapper ueber USB auf die SD-Karte im EverDrive schreiben und
// zurueckholen. Reine Logik ohne seriellen Anschluss: der Kartenzugriff kommt
// von aussen, damit der Selbsttest sie mit einer nachgestellten Karte prueft.
//
// Ablauf je Datei: Original nach ORIG_BACKUP sichern und zuruecklesen, Kern
// schreiben, zuruecklesen, vergleichen. Ohne gelungene Sicherung bleibt die
// Datei unveraendert. RAW-NES-Kerne gelten nie als Original.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace rawnes {

using KernDaten = std::vector<uint8_t>;
using KernSatz = std::map<std::string, KernDaten>;   // "000.RBF" -> Inhalt

// Rueckgabe je Aufruf: 0 gut, >0 Fehlercode der Karte, <0 Leitungsfehler.
class Kartenzugriff {
public:
    struct Eintrag {
        std::string name;
        uint32_t groesse = 0;
        bool ordner = false;
    };
    virtual ~Kartenzugriff() = default;
    virtual int liste(const std::string& pfad, std::vector<Eintrag>& aus) = 0;
    virtual int ordnerAnlegen(const std::string& pfad) = 0;
    virtual int lesen(const std::string& pfad, uint32_t groesse, KernDaten& aus) = 0;
    virtual int schreiben(const std::string& pfad, const KernDaten& daten) = 0;
};

struct MapperBefund {
    bool leitungsfehler = false;
    bool keinOrdner = false;                  // EDN8/MAPS fehlt auf der Karte
    std::vector<std::string> noetig;          // fehlen oder weichen ab
    std::vector<std::string> zuSichern;       // davon: Original ohne Sicherung
    std::vector<std::string> gesichert;       // Original in ORIG_BACKUP vorhanden
    std::vector<std::string> zurueck;         // davon: auf der Karte liegt nicht das Original
};

struct MapperErgebnis {
    bool leitungsfehler = false;
    int gesichert = 0;
    std::vector<std::string> fertig;
    std::vector<std::string> fehler;          // Dateinamen
};

class MapperUsb {
public:
    static constexpr const char* kOrdner = "EDN8/MAPS";
    static constexpr const char* kSicherung = "EDN8/MAPS/ORIG_BACKUP";

    MapperUsb(Kartenzugriff& karte, const KernSatz& kerne) : karte_(karte), kerne_(kerne) {}

    MapperBefund pruefen();
    MapperErgebnis einrichten(const std::vector<std::string>& dateien);
    MapperErgebnis zurueckholen(const std::vector<std::string>& dateien);

    // Kern aus irgendeiner RAW-NES-Fassung?
    static bool eigenerKern(const KernDaten& daten);
    static bool eigeneGroesse(uint32_t groesse);

private:
    // Rueckgabe wie Kartenzugriff; istOriginal nur bei 0 gueltig.
    int istOriginal(const std::string& pfad, uint32_t groesse, const std::string& name, bool& original);
    int schreibenGeprueft(const std::string& pfad, const KernDaten& daten);
    // Steckt die Datei `pfad` in der Sicherung? Auch ihr Anfang genuegt
    // (abgebrochenes Zurueckholen).
    int inSicherung(const std::string& pfad, uint32_t groesse, const std::string& bak, uint32_t bakGroesse, bool& gleich);
    // Abweichende Sicherung als 000_OL1.RBF ... 000_OL9.RBF danebenlegen.
    int beiseite(const std::string& name, uint32_t groesse, const std::vector<Kartenzugriff::Eintrag>& sicher);

    Kartenzugriff& karte_;
    const KernSatz& kerne_;
};

}  // namespace rawnes