#include "luecke.h"

#include <algorithm>

#include "rc_adressen.h"

namespace {

bool Verkettet(const rc_condition_t* c) { return c->type >= RC_CONDITION_ADD_SOURCE; }

// Ruft f(erste, letzte) fuer jede Kette auf: verkettete Bedingungen und die
// einfache, zu der sie gehoeren.
template <class F>
void Ketten(rc_condset_t* s, F&& f) {
    rc_condition_t* anfang = s->conditions;
    for (rc_condition_t* c = anfang; c; c = c->next) {
        if (Verkettet(c) && c->next) continue;
        f(anfang, c);
        anfang = c->next;
    }
}

template <class F>
bool Irgendeine(const rc_condition_t* a, const rc_condition_t* e, F&& f) {
    for (const rc_condition_t* c = a;; c = c->next) {
        if (f(c)) return true;
        if (c == e) return false;
    }
}

bool MitZiel(const rc_condition_t* c) { return c->required_hits != 0; }

} // namespace

void Lueckenschutz::einrichten(rc_trigger_t* t) {
    t_ = t;
    gruppen_.clear();
    sichere_.clear();
    prior_.clear();
    setztZurueck_ = ziele_ = false;
    neu();
    if (!t) return;
    if (t->requirement) gruppen_.push_back(t->requirement);
    for (rc_condset_t* s = t->alternative; s; s = s->next) gruppen_.push_back(s);
    for (rc_condset_t* s : gruppen_) {
        bool pauseMitZiel = false;
        Ketten(s, [&](rc_condition_t* a, rc_condition_t* e) {
            const bool ziel = Irgendeine(a, e, MitZiel);
            ziele_ |= ziel;
            if (e->type == RC_CONDITION_PAUSE_IF && ziel) pauseMitZiel = true;
            if (e->type == RC_CONDITION_RESET_IF ||
                Irgendeine(a, e, [](const rc_condition_t* c) { return c->type == RC_CONDITION_RESET_NEXT_IF; }))
                setztZurueck_ = true;
        });
        if (pauseMitZiel) continue;
        Ketten(s, [&](rc_condition_t* a, rc_condition_t* e) {
            if (e->type == RC_CONDITION_RESET_IF && !Irgendeine(a, e, MitZiel)) sichere_.push_back({s, e});
        });
    }
    rawnes_prior_werte(t, [](const rc_memref_value_t* w, void* ud) {
        auto* l = static_cast<std::vector<const rc_memref_value_t*>*>(ud);
        if (std::find(l->begin(), l->end(), w) == l->end()) l->push_back(w);
    }, &prior_);
}

void Lueckenschutz::neu() {
    fehlt_ = offenBilder_ = 0;
    offen_.clear();
    unsicher_ = blockiert_ = false;
}

void Lueckenschutz::anwenden(uint32_t fehlend, bool alleNull) {
    for (rc_condset_t* s : gruppen_) {
        bool ruecksetzen = false, verrechnet = false;
        for (rc_condition_t* c = s->conditions; c; c = c->next) {
            ruecksetzen |= c->type == RC_CONDITION_RESET_IF;
            verrechnet |= c->type == RC_CONDITION_SUB_HITS || c->type == RC_CONDITION_ADD_HITS;
            // AddHits und SubHits wirken bis zur naechsten Bedingung mit
            // Zielzahl weiter, auch ueber die eigene Kette hinaus.
            if (c->type == RC_CONDITION_SUB_HITS) c->current_hits += fehlend;
            if (c->type == RC_CONDITION_ADD_HITS && (setztZurueck_ || alleNull)) c->current_hits = 0;
        }
        Ketten(s, [&](rc_condition_t* a, rc_condition_t* e) {
            const bool ziel = Irgendeine(a, e, MitZiel);
            bool folge = false;     // Zielzahl vor oder an einem ResetNextIf
            bool davor = false;
            for (const rc_condition_t* c = a;; c = c->next) {
                davor |= MitZiel(c);
                if (c->type == RC_CONDITION_RESET_NEXT_IF && davor) folge = true;
                if (c == e) break;
            }
            if (folge) blockiert_ = true;
            if (e->type == RC_CONDITION_RESET_IF) {
                if (ziel) blockiert_ = true;
                return;
            }
            if (e->type == RC_CONDITION_PAUSE_IF) {
                if (!ziel) return;
                if (ruecksetzen || verrechnet || !e->required_hits) blockiert_ = true;
                else e->current_hits = e->required_hits;
                return;
            }
            for (rc_condition_t* c = a;; c = c->next) {
                if (c->type != RC_CONDITION_SUB_HITS && (setztZurueck_ || alleNull)) c->current_hits = 0;
                if (c == e) break;
            }
        });
    }
}

void Lueckenschutz::stillstand(uint32_t bilder, rc_peek_t letzteWerte, void* ud) {
    if (!t_ || t_->state == RC_TRIGGER_STATE_TRIGGERED) return;
    if (fehlt_) { fehlt_ += bilder; return; }
    std::vector<uint32_t> vorher;
    for (rc_condset_t* s : gruppen_)
        for (rc_condition_t* c = s->conditions; c; c = c->next) vorher.push_back(c->current_hits);
    const uint8_t stand = t_->state;
    for (uint32_t i = 0; i < bilder; ++i) {
        rc_evaluate_trigger(t_, letzteWerte, ud, nullptr);
        t_->state = stand;
    }
    size_t k = 0;
    for (rc_condset_t* s : gruppen_) {
        Ketten(s, [&](rc_condition_t* a, rc_condition_t* e) {
            const bool limit = e->type == RC_CONDITION_RESET_IF || e->type == RC_CONDITION_PAUSE_IF ||
                Irgendeine(a, e, [](const rc_condition_t* c) { return c->type == RC_CONDITION_RESET_NEXT_IF; });
            for (rc_condition_t* c = a;; c = c->next) {
                if (!limit && c->type != RC_CONDITION_SUB_HITS) c->current_hits = std::min(c->current_hits, vorher[k]);
                ++k;
                if (c == e) break;
            }
        });
    }
    if (!offen_.empty()) offenBilder_ += bilder;
}

bool Lueckenschutz::sicherZurueckgesetzt() const {
    for (const Ruecksetzer& r : sichere_)
        if (!r.gruppe->is_paused && (r.bedingung->is_true & 0x02)) return true;
    return false;
}

bool Lueckenschutz::bild(rc_peek_t lesen, void* ud) {
    if (fehlt_) {
        if (t_->state == RC_TRIGGER_STATE_TRIGGERED) { fehlt_ = 0; return false; }
        anwenden(fehlt_ + 1, false);            // dieses Bild zaehlt noch nicht mit
        // Seit dem Start immer erfuellt: ob das in der Luecke so blieb, ist offen.
        if (t_->state == RC_TRIGGER_STATE_WAITING) blockiert_ = true;
        std::vector<uint32_t> zaehler;
        for (rc_condset_t* s : gruppen_)
            for (rc_condition_t* c = s->conditions; c; c = c->next) zaehler.push_back(c->current_hits);
        const uint8_t stand = t_->state;
        for (int i = 0; i < 2; ++i) {
            rc_evaluate_trigger(t_, lesen, ud, nullptr);
            t_->state = stand;
        }
        size_t k = 0;
        for (rc_condset_t* s : gruppen_)
            for (rc_condition_t* c = s->conditions; c; c = c->next) c->current_hits = zaehler[k++];
        fehlt_ = offenBilder_ = 0;
        offen_ = prior_;
        unsicher_ = true;
        return false;
    }
    const uint8_t r = (uint8_t)rc_evaluate_trigger(t_, lesen, ud, nullptr);
    if (!unsicher_) return r == RC_TRIGGER_STATE_TRIGGERED;
    // Noch nie unerfuellt gewesen: rcheevos hat eben alle Zaehler geloescht.
    if (r == RC_TRIGGER_STATE_WAITING) blockiert_ = true;
    bool gilt = true;
    if (!offen_.empty()) {
        ++offenBilder_;
        offen_.erase(std::remove_if(offen_.begin(), offen_.end(),
                                    [](const rc_memref_value_t* w) { return w->changed != 0; }), offen_.end());
        // Bis hierher wurde mit unbekannten Prior-Werten gezaehlt. Ohne
        // Zielzahlen haengt das Ergebnis nur an diesem Bild und stimmt.
        gilt = offen_.empty() && !ziele_;
        if (offen_.empty()) {
            anwenden(offenBilder_, true);
            offenBilder_ = 0;
        }
    } else if (sicherZurueckgesetzt()) {
        blockiert_ = unsicher_ = false;
    }
    if (r != RC_TRIGGER_STATE_TRIGGERED) return false;
    if (gilt && !blockiert_) return true;
    t_->state = RC_TRIGGER_STATE_ACTIVE;
    return false;
}
