// Auswertung einer Bedingung, wenn Bilder fehlen.
//
// Was in einem fehlenden Bild geschah, ist nicht bekannt. Nach einer Luecke gilt
// deshalb immer der unguenstigste Fall: Die Bedingung darf seltener erfuellt
// sein als mit allen Bildern, nie oefter.
//  - Trefferzaehler, die ein Ruecksetzen verpasst haben koennen, beginnen neu.
//  - SubHits gilt in jedem fehlenden Bild als erfuellt.
//  - PauseIf mit Zielzahl gilt als erreicht.
//  - Das erste Bild nach der Luecke liefert nur Ausgangswerte (Delta).
//  - Prior-Werte zaehlen erst, wenn sich die Adresse wieder geaendert hat.
//  - Laesst sich der unguenstigste Fall nicht festlegen, ruht das Achievement,
//    bis eine eindeutige Ruecksetzbedingung (ResetIf) erfuellt ist. Danach sind
//    alle Zaehler wieder sicher bekannt.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rc_runtime_types.h"

class Lueckenschutz {
public:
    void einrichten(rc_trigger_t* t);
    // Vor dem naechsten Bild fehlen so viele Bilder.
    void luecke(uint32_t fehlend) { fehlt_ += fehlend; }
    // Das Spiel hat so viele Bilder ohne VBlank-Interrupt verbracht (Ueberlast):
    // Die letzten Werte galten weiter. Zeitlimits (ResetIf, PauseIf, SubHits)
    // laufen mit, alle anderen Zaehler steigen nicht.
    void stillstand(uint32_t bilder, rc_peek_t letzteWerte, void* ud);
    // Alles wie nach dem Laden: Zaehler hat der Aufrufer geloescht.
    void neu();
    // Ein Bild auswerten. true = loest jetzt aus.
    bool bild(rc_peek_t lesen, void* ud);
    bool ruht() const { return blockiert_; }
    // Es laeuft nichts, was von Bild zu Bild weiterzaehlt.
    bool stetig() const { return !fehlt_ && offen_.empty(); }

private:
    void anwenden(uint32_t fehlend, bool alleNull);
    bool sicherZurueckgesetzt() const;

    struct Ruecksetzer { const rc_condset_t* gruppe; const rc_condition_t* bedingung; };
    rc_trigger_t* t_ = nullptr;
    std::vector<rc_condset_t*> gruppen_;
    std::vector<Ruecksetzer> sichere_;
    std::vector<const rc_memref_value_t*> prior_, offen_;
    uint32_t fehlt_ = 0, offenBilder_ = 0;
    bool setztZurueck_ = false, ziele_ = false;
    bool unsicher_ = false, blockiert_ = false;
};
