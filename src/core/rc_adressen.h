// Feste Speicheradressen einer von rcheevos gelesenen Bedingung.
#pragma once
#include "rc_runtime_types.h"

#ifdef __cplusplus
extern "C" {
#endif

// bytes: tatsaechlich benutzte Bytes, gelesen: von rcheevos angeforderte Bytes
// (3-Byte-Werte werden mit 4 Bytes gelesen). Ziele von Verweisen (AddAddress)
// sind nicht dabei, sie stehen erst zur Laufzeit fest.
typedef void (*rawnes_adresse_fn)(uint32_t adresse, uint32_t bytes, uint32_t gelesen, void* ud);

void rawnes_trigger_adressen(rc_trigger_t* t, rawnes_adresse_fn fn, void* ud);
void rawnes_lboard_adressen(rc_lboard_t* lb, rawnes_adresse_fn fn, void* ud);
void rawnes_treffer_loeschen(rc_trigger_t* t);

#ifdef __cplusplus
}
#endif