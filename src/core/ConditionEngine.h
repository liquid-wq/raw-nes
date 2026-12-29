// Auswertung der Achievement- und Leaderboard-Bedingungen mit rcheevos, der
// offiziellen Bibliothek von RetroAchievements.
//
// Der Speicher kommt als RamMap (ein Bild). Fehlt ein Wert, den eine Bedingung
// gerade braucht, wird dieses Bild fuer sie nicht gewertet; fehlende() nennt
// die Adressen. Das betrifft die Ziele von Verweisen (AddAddress), die erst
// zur Laufzeit feststehen.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "luecke.h"

namespace rawnes {

using RamMap = std::map<uint32_t, uint8_t>;

// $0800-$1FFF zeigt den Arbeitsspeicher $0000-$07FF noch dreimal; gelesen wird
// immer die Grundadresse.
inline uint32_t raByteToPhys(uint32_t raAddr) {
    const uint32_t a = raAddr & 0xFFFF;
    return a <= 0x1FFF ? (a & 0x07FF) : a;
}

// Alle festen Adressen, die diese Achievements brauchen (ohne Verweisziele).
std::vector<uint32_t> collectAddresses(
    const std::vector<std::pair<std::string, std::string>>& idAndMem);

class AchievementRuntime {
public:
    explicit AchievementRuntime(const std::string& memaddr);
    AchievementRuntime(AchievementRuntime&&) = default;
    AchievementRuntime& operator=(AchievementRuntime&&) = default;

    bool unsupported() const { return trigger_ == nullptr; }

    // Spielneustart: alles von vorn. Eine Bedingung, die schon erfuellt ist,
    // muss danach erst einmal nicht erfuellt sein.
    void neustart();
    // Speicherstand geladen: Zaehler auf null, Prior-Werte laufen weiter.
    // Fehlen davor Bilder, ruht das Achievement, bis sich jede Adresse mit
    // Prior-Wert wieder geaendert hat. Hat es Zaehler, die ein Ausloesen
    // verhindern, gelten fuer sie die Regeln aus luecke.h.
    void reset(uint32_t fehlt = 0);
    // Vor dem naechsten Bild fehlen so viele Bilder: danach loest nichts aus,
    // was mit allen Bildern nicht ausgeloest haette (luecke.h).
    void luecke(uint32_t bilder = 1);
    // Vor dem naechsten Bild stand das Spiel so viele Bilder lang ohne NMI,
    // letztes = das Bild davor (luecke.h).
    void stillstand(uint32_t bilder, const RamMap& letztes);

    // Je Bild einmal. true = Achievement loest jetzt aus. prev == nullptr:
    // das Bild dient nur als Ausgangswert.
    bool update(const RamMap& ram, const RamMap* prev);
    // Bild uebernehmen, solange noch nicht alle Adressen bestaetigt sind.
    void vorlauf(const RamMap& ram);

    const std::set<uint32_t>& fehlende() const { return fehlend_; }

    struct ProgressInfo { int current = 0; int target = 0; bool hasProgress = false; };
    ProgressInfo progress() const;

private:
    int auswerten(const RamMap& ram);
    void aufbauen();
    void priorUnbekannt();
    void priorPruefen();

    std::string mem_;
    std::vector<std::max_align_t> puffer_;
    rc_trigger_t* trigger_ = nullptr;
    std::vector<const rc_memref_value_t*> offen_;   // Prior-Wert unbekannt
    bool benutzt_ = false, lueckeDavor_ = false, sperrzaehler_ = false;
    bool einstieg_ = false;   // offen_ stammt vom Einstieg ins laufende Spiel
    std::set<uint32_t> egal_;      // mitgelesen, aber ohne Einfluss
    std::set<uint32_t> fehlend_;
    Lueckenschutz schutz_;
    bool verweise_ = false;
    std::vector<std::max_align_t> merker_;   // Zustand vor dem Bild, bei Verweisen
    bool anfang_ = true;
};

class LeaderboardRuntime {
public:
    LeaderboardRuntime(long long id, std::string title, std::string format,
                       const std::string& startMem, const std::string& cancelMem,
                       const std::string& submitMem, const std::string& valueMem);
    LeaderboardRuntime(LeaderboardRuntime&&) = default;
    LeaderboardRuntime& operator=(LeaderboardRuntime&&) = default;

    long long id() const { return id_; }
    const std::string& title() const { return title_; }
    const std::string& format() const { return format_; }
    bool unsupported() const { return lboard_ == nullptr; }
    const std::set<uint32_t>& adressen() const { return adressen_; }
    const std::set<uint32_t>& fehlende() const { return fehlend_; }
    bool laeuft() const { return lboard_ && lboard_->state == RC_LBOARD_STATE_STARTED; }
    void neustart();
    // Speicherstand geladen, davor fehlen so viele Bilder.
    void reset(uint32_t fehlt = 0);
    // Bilder fehlen: Ein laufender Versuch ist nicht mehr sicher und endet ohne
    // Meldung an den Server. true = es lief einer. Ein Versuch kann in der Luecke
    // auch begonnen haben. Deshalb zaehlt der naechste Start erst, wenn eine
    // Abbruch- oder Abschlussbedingung erfuellt und die Startbedingung danach
    // unerfuellt war. Mit Zielzahlen in diesen Bedingungen ruht die Bestenliste
    // bis zum Neustart oder Laden.
    bool luecke();
    // Spiel stand so viele Bilder ohne NMI: Zeitwerte laufen mit.
    void stillstand(uint32_t bilder, const RamMap& letztes);

    enum class Event { None, Start, Cancel, Submit };
    Event update(const RamMap& ram, const RamMap* prev, double* outValue);
    void vorlauf(const RamMap& ram);

private:
    int auswerten(const RamMap& ram, int32_t* wert);
    void priorUnbekannt();
    void priorPruefen();

    long long id_;
    std::string title_;
    std::string format_;
    std::string mem_;
    std::vector<std::max_align_t> puffer_;
    rc_lboard_t* lboard_ = nullptr;
    std::set<uint32_t> adressen_;
    std::set<uint32_t> egal_;
    std::set<uint32_t> fehlend_;
    std::vector<const rc_memref_value_t*> offen_;   // Prior-Wert unbekannt
    bool anfang_ = true, benutzt_ = false;
    bool zielzahlen_ = false;      // in Start, Abbruch oder Abschluss
    bool luecke_ = false, beendet_ = false;
};

} // namespace rawnes