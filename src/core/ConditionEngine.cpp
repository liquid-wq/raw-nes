#include "ConditionEngine.h"

#include <algorithm>

#include "rc_adressen.h"

namespace rawnes {

namespace {

struct Lesezugriff {
    const RamMap* ram;
    const std::set<uint32_t>* egal;
    std::set<uint32_t>* fehlend;
};

uint32_t RC_CCONV Lesen(uint32_t adresse, uint32_t bytes, void* ud) {
    auto* z = static_cast<Lesezugriff*>(ud);
    uint32_t wert = 0;
    for (uint32_t i = 0; i < bytes; ++i) {
        const uint32_t a = adresse + i;
        const uint32_t phys = a <= 0xFFFF ? raByteToPhys(a) : a;
        const auto it = z->ram->find(phys);
        if (it != z->ram->end()) wert |= (uint32_t)it->second << (8 * i);
        else if (!z->egal->count(phys)) z->fehlend->insert(phys);
    }
    return wert;
}

struct Sammler {
    std::set<uint32_t> noetig, gelesen;
    bool ausserhalb = false;
};

void Sammeln(uint32_t adresse, uint32_t bytes, uint32_t gelesen, void* ud) {
    auto* s = static_cast<Sammler*>(ud);
    for (uint32_t i = 0; i < gelesen; ++i) {
        const uint32_t a = adresse + i;
        if (a > 0xFFFF && i < bytes) { s->ausserhalb = true; return; }
        const uint32_t phys = a <= 0xFFFF ? raByteToPhys(a) : a;
        if (i < bytes) s->noetig.insert(phys);
        s->gelesen.insert(phys);
    }
}

std::set<uint32_t> Ueberzaehlig(const Sammler& s) {
    std::set<uint32_t> r;
    for (uint32_t a : s.gelesen) if (!s.noetig.count(a)) r.insert(a);
    return r;
}

bool Leer(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

std::vector<std::max_align_t> Puffer(int bytes) {
    return std::vector<std::max_align_t>((size_t)bytes / sizeof(std::max_align_t) + 1);
}

rc_trigger_t* TriggerLesen(const std::string& mem, std::vector<std::max_align_t>& puffer) {
    if (Leer(mem)) return nullptr;
    const int n = rc_trigger_size(mem.c_str());
    if (n < 0) return nullptr;
    puffer = Puffer(n);
    return rc_parse_trigger(puffer.data(), mem.c_str(), nullptr, 0);
}

bool Zielzahlen(const rc_condset_t* s) {
    for (const rc_condition_t* c = s ? s->conditions : nullptr; c; c = c->next)
        if (c->required_hits) return true;
    return false;
}

void PriorMerken(const rc_memref_value_t* w, void* ud) {
    auto* l = static_cast<std::vector<const rc_memref_value_t*>*>(ud);
    if (std::find(l->begin(), l->end(), w) == l->end()) l->push_back(w);
}

void PriorPruefen(std::vector<const rc_memref_value_t*>& l) {
    l.erase(std::remove_if(l.begin(), l.end(), [](const rc_memref_value_t* w) { return w->changed != 0; }), l.end());
}

// Zaehler, die ein Ausloesen verhindern: SubHits, Zielzahlen an ResetIf,
// PauseIf und ResetNextIf. Zu kleine Staende wuerden hier zu frueh ausloesen.
bool Sperrzaehler(const rc_condset_t* s) {
    if (!s) return false;
    bool ziel = false;
    for (const rc_condition_t* c = s->conditions; c; c = c->next) {
        ziel |= c->required_hits != 0;
        if (c->type == RC_CONDITION_SUB_HITS) return true;
        if (ziel && (c->type == RC_CONDITION_RESET_IF || c->type == RC_CONDITION_PAUSE_IF ||
                     c->type == RC_CONDITION_RESET_NEXT_IF)) return true;
        if (c->type < RC_CONDITION_ADD_SOURCE) ziel = false;
    }
    return false;
}

} // namespace

std::vector<uint32_t> collectAddresses(
    const std::vector<std::pair<std::string, std::string>>& idAndMem) {
    std::set<uint32_t> alle;
    for (const auto& eintrag : idAndMem) {
        std::vector<std::max_align_t> puffer;
        Sammler s;
        rawnes_trigger_adressen(TriggerLesen(eintrag.second, puffer), &Sammeln, &s);
        alle.insert(s.noetig.begin(), s.noetig.end());
    }
    return {alle.begin(), alle.end()};
}

// ================= Achievements =================

AchievementRuntime::AchievementRuntime(const std::string& memaddr) : mem_(memaddr) { aufbauen(); }

void AchievementRuntime::aufbauen() {
    trigger_ = TriggerLesen(mem_, puffer_);
    if (!trigger_) return;
    Sammler s;
    rawnes_trigger_adressen(trigger_, &Sammeln, &s);
    if (s.ausserhalb) { trigger_ = nullptr; return; }
    egal_ = Ueberzaehlig(s);
    verweise_ = mem_.find("I:") != std::string::npos || mem_.find("i:") != std::string::npos;
    schutz_.einrichten(trigger_);
    sperrzaehler_ = Sperrzaehler(trigger_->requirement);
    for (const rc_condset_t* a = trigger_->alternative; a; a = a->next) sperrzaehler_ |= Sperrzaehler(a);
}

void AchievementRuntime::neustart() {
    if (!trigger_) return;
    aufbauen();
    fehlend_.clear();
    offen_.clear();
    benutzt_ = lueckeDavor_ = einstieg_ = false;
    anfang_ = true;
}

void AchievementRuntime::reset(uint32_t fehlt) {
    if (!trigger_) return;
    const bool sicher = !fehlt && !lueckeDavor_ && !anfang_ && offen_.empty() && schutz_.stetig();
    rc_reset_trigger(trigger_);
    schutz_.neu();
    lueckeDavor_ = einstieg_ = false;
    // Wie rcheevos: Das erste Bild danach zaehlt schon mit.
    if (benutzt_ && sicher) return;
    anfang_ = true;
    if (benutzt_) luecke(std::max<uint32_t>(fehlt, 1));
}

void AchievementRuntime::priorUnbekannt() {
    offen_.clear();
    if (!benutzt_) return;
    rawnes_prior_werte(trigger_, &PriorMerken, &offen_);
}

void AchievementRuntime::priorPruefen() {
    PriorPruefen(offen_);
}

void AchievementRuntime::luecke(uint32_t bilder) {
    if (!trigger_ || !benutzt_) return;
    if (!sperrzaehler_ && (anfang_ || !offen_.empty())) {
        priorUnbekannt();
        anfang_ = true;
        return;
    }
    offen_.clear();
    anfang_ = false;
    schutz_.luecke(bilder);
    lueckeDavor_ = true;
}

void AchievementRuntime::stillstand(uint32_t bilder, const RamMap& letztes) {
    if (!trigger_ || anfang_ || !offen_.empty()) return;
    Lesezugriff z{&letztes, &egal_, &fehlend_};
    schutz_.stillstand(bilder, &Lesen, &z);
    fehlend_.clear();
}

int AchievementRuntime::auswerten(const RamMap& ram) {
    fehlend_.clear();
    Lesezugriff z{&ram, &egal_, &fehlend_};
    return rc_evaluate_trigger(trigger_, &Lesen, &z, nullptr);
}

bool AchievementRuntime::update(const RamMap& ram, const RamMap* prev) {
    if (!trigger_) return false;
    if (!prev) anfang_ = true;
    if (anfang_) {
        // Werte erst einmal uebernehmen, sonst gilt der erste Wert als Aenderung.
        // Danach nur feststellen, ob die Bedingung schon erfuellt ist.
        const auto vorher = trigger_->state;
        auswerten(ram);
        rawnes_treffer_loeschen(trigger_);
        trigger_->state = vorher;
        const bool ausgeloest = auswerten(ram) == RC_TRIGGER_STATE_TRIGGERED;
        const bool unvollstaendig = !fehlend_.empty();
        // Sonst gelten die Treffer: Dieses Bild ist das erste gezaehlte.
        if (unvollstaendig || ausgeloest) rawnes_treffer_loeschen(trigger_);
        if (unvollstaendig && vorher == RC_TRIGGER_STATE_WAITING) trigger_->state = RC_TRIGGER_STATE_WAITING;
        else if (ausgeloest) trigger_->state = RC_TRIGGER_STATE_ACTIVE;
        schutz_.neu();
        lueckeDavor_ = false;
        // Beim Einstieg ins laufende Spiel sind die Prior-Werte nicht bekannt.
        const bool einstieg = !benutzt_;
        if (!unvollstaendig) benutzt_ = true;
        if (unvollstaendig || einstieg) priorUnbekannt();
        if (einstieg) einstieg_ = true;
        anfang_ = unvollstaendig;
        return false;
    }
    if (!offen_.empty()) {
        // Nach dem Einstieg bleibt der Zustand erhalten; nach dem Laden muss die
        // Bedingung erst wieder unerfuellt sein.
        if (einstieg_) rawnes_treffer_loeschen(trigger_);
        else rc_reset_trigger(trigger_);
        const bool ausgeloest = auswerten(ram) == RC_TRIGGER_STATE_TRIGGERED;
        priorPruefen();
        // Alle Prior-Werte sind jetzt gesehen: Dieses Bild gilt schon.
        if (einstieg_ && offen_.empty() && fehlend_.empty()) return ausgeloest;
        if (ausgeloest) trigger_->state = RC_TRIGGER_STATE_ACTIVE;
        if (!offen_.empty() || !fehlend_.empty()) rawnes_treffer_loeschen(trigger_);
        if (!fehlend_.empty()) {
            priorUnbekannt();
            anfang_ = true;
        }
        return false;
    }
    lueckeDavor_ = false;
    // Zeigt ein Verweis auf eine noch nicht gelesene Stelle, darf dieses Bild
    // nichts veraendern: Es zaehlt als fehlend.
    Lueckenschutz schutzDavor;
    if (verweise_) {
        merker_ = puffer_;
        schutzDavor = schutz_;
    }
    fehlend_.clear();
    Lesezugriff z{&ram, &egal_, &fehlend_};
    const bool ausgeloest = schutz_.bild(&Lesen, &z);
    if (fehlend_.empty()) return ausgeloest;
    if (verweise_) {
        std::copy(merker_.begin(), merker_.end(), puffer_.begin());
        schutz_ = schutzDavor;
        schutz_.luecke(1);
    } else {
        anfang_ = true;
    }
    return false;
}

void AchievementRuntime::vorlauf(const RamMap& ram) {
    if (!trigger_) return;
    const auto vorher = trigger_->state;
    if (lueckeDavor_) priorUnbekannt();
    const bool folgt = !anfang_ && !lueckeDavor_;   // schliesst an das Bild davor an
    lueckeDavor_ = false;
    // Jedes Bild gilt als das erste gezaehlte, bis alle Adressen bestaetigt sind.
    rc_reset_trigger(trigger_);
    auswerten(ram);
    if (!fehlend_.empty()) rawnes_treffer_loeschen(trigger_);
    schutz_.neu();
    if (!fehlend_.empty()) priorUnbekannt();
    else {
        const bool einstieg = !benutzt_;
        benutzt_ = true;
        if (einstieg) { priorUnbekannt(); einstieg_ = true; }
        else if (folgt) priorPruefen();
    }
    if (!fehlend_.empty()) trigger_->state = vorher;
    anfang_ = !fehlend_.empty();
}

AchievementRuntime::ProgressInfo AchievementRuntime::progress() const {
    ProgressInfo info;
    if (!trigger_) return info;
    if (trigger_->measured_target > 1) {
        const uint32_t wert = trigger_->measured_value == 0xFFFFFFFFu ? 0 : trigger_->measured_value;
        info.current = (int)std::min(wert, trigger_->measured_target);
        info.target = (int)trigger_->measured_target;
        info.hasProgress = true;
        return info;
    }
    if (!trigger_->requirement) return info;
    // Sonst die Bedingung mit den meisten noetigen Treffern.
    for (const rc_condition_t* c = trigger_->requirement->conditions; c; c = c->next) {
        if (c->required_hits > 1 && (int)c->required_hits > info.target) {
            info.current = (int)std::min(c->current_hits, c->required_hits);
            info.target = (int)c->required_hits;
            info.hasProgress = true;
        }
    }
    return info;
}

// ================= Leaderboards =================

LeaderboardRuntime::LeaderboardRuntime(long long id, std::string title, std::string format,
                                       const std::string& startMem, const std::string& cancelMem,
                                       const std::string& submitMem, const std::string& valueMem)
    : id_(id), title_(std::move(title)), format_(std::move(format)) {
    if (Leer(startMem) || Leer(cancelMem) || Leer(submitMem) || Leer(valueMem)) return;
    mem_ = "STA:" + startMem + "::CAN:" + cancelMem + "::SUB:" + submitMem + "::VAL:" + valueMem;
    const int n = rc_lboard_size(mem_.c_str());
    if (n < 0) return;
    puffer_ = Puffer(n);
    lboard_ = rc_parse_lboard(puffer_.data(), mem_.c_str(), nullptr, 0);
    if (!lboard_) return;
    Sammler s;
    rawnes_lboard_adressen(lboard_, &Sammeln, &s);
    if (s.ausserhalb) { lboard_ = nullptr; return; }
    adressen_ = s.noetig;
    egal_ = Ueberzaehlig(s);
    for (const rc_trigger_t* t : {&lboard_->start, &lboard_->cancel, &lboard_->submit}) {
        zielzahlen_ |= Zielzahlen(t->requirement);
        for (const rc_condset_t* c = t->alternative; c; c = c->next) zielzahlen_ |= Zielzahlen(c);
    }
}

void LeaderboardRuntime::neustart() {
    if (!lboard_) return;
    puffer_ = Puffer(rc_lboard_size(mem_.c_str()));
    lboard_ = rc_parse_lboard(puffer_.data(), mem_.c_str(), nullptr, 0);
    fehlend_.clear();
    offen_.clear();
    anfang_ = true;
    benutzt_ = luecke_ = beendet_ = false;
}

void LeaderboardRuntime::reset(uint32_t fehlt) {
    if (!lboard_) return;
    const bool sicher = !fehlt && !anfang_ && offen_.empty();
    rc_reset_lboard(lboard_);
    luecke_ = beendet_ = false;
    if (benutzt_ && !sicher) luecke();
}

bool LeaderboardRuntime::luecke() {
    if (!lboard_ || !benutzt_) return false;
    const bool lief = laeuft();
    rc_reset_lboard(lboard_);
    priorUnbekannt();
    anfang_ = luecke_ = true;
    beendet_ = false;
    return lief;
}

void LeaderboardRuntime::priorUnbekannt() {
    offen_.clear();
    rawnes_lboard_prior_werte(lboard_, &PriorMerken, &offen_);
}

void LeaderboardRuntime::priorPruefen() { PriorPruefen(offen_); }

void LeaderboardRuntime::stillstand(uint32_t bilder, const RamMap& letztes) {
    if (!lboard_ || anfang_ || lboard_->state != RC_LBOARD_STATE_STARTED) return;
    // Der Abschluss darf dadurch nicht vorzeitig kommen.
    std::vector<uint32_t> treffer;
    auto jeder = [&](auto&& f) {
        if (lboard_->submit.requirement)
            for (rc_condition_t* c = lboard_->submit.requirement->conditions; c; c = c->next) f(c);
        for (rc_condset_t* s = lboard_->submit.alternative; s; s = s->next)
            for (rc_condition_t* c = s->conditions; c; c = c->next) f(c);
    };
    jeder([&](rc_condition_t* c) { treffer.push_back(c->current_hits); });
    int32_t wert = 0;
    for (uint32_t i = 0; i < bilder; ++i) {
        auswerten(letztes, &wert);
        lboard_->state = RC_LBOARD_STATE_STARTED;
    }
    size_t k = 0;
    jeder([&](rc_condition_t* c) { c->current_hits = std::min(c->current_hits, treffer[k++]); });
    fehlend_.clear();
}

int LeaderboardRuntime::auswerten(const RamMap& ram, int32_t* wert) {
    fehlend_.clear();
    Lesezugriff z{&ram, &egal_, &fehlend_};
    return rc_evaluate_lboard(lboard_, wert, &Lesen, &z, nullptr);
}

LeaderboardRuntime::Event LeaderboardRuntime::update(const RamMap& ram, const RamMap* prev, double* outValue) {
    if (!lboard_) return Event::None;
    int32_t wert = 0;
    if (anfang_ || !prev) {
        // Werte uebernehmen, sonst gilt der erste Wert als Aenderung.
        auswerten(ram, &wert);
        rc_reset_lboard(lboard_);
        anfang_ = !fehlend_.empty();
        if (anfang_) {
            if (benutzt_) luecke();
            return Event::None;
        }
        if (!benutzt_) priorUnbekannt();
        benutzt_ = true;
        if (luecke_ || !offen_.empty()) return Event::None;
        // Sonst ist dieses Bild das erste gezaehlte.
    }
    if (luecke_ || !offen_.empty()) {
        // Lief gerade ein Versuch, endet er mit Abbruch oder Abschluss. Ist die
        // Startbedingung danach unerfuellt, ist der Stand wieder sicher bekannt.
        lboard_->state = beendet_ ? RC_LBOARD_STATE_CANCELED : RC_LBOARD_STATE_STARTED;
        auswerten(ram, &wert);
        const auto stand = lboard_->state;
        if (!fehlend_.empty()) {
            luecke();
            return Event::None;
        }
        const bool bekannt = offen_.empty();
        priorPruefen();
        rc_reset_lboard(lboard_);
        if (!luecke_ || !bekannt || zielzahlen_) {
            beendet_ = false;
        } else if (beendet_) {
            beendet_ = false;
            if (stand == RC_LBOARD_STATE_ACTIVE) {
                lboard_->state = RC_LBOARD_STATE_ACTIVE;
                luecke_ = false;
            }
        } else {
            beendet_ = stand != RC_LBOARD_STATE_STARTED;
        }
        return Event::None;
    }
    const auto vorher = lboard_->state;
    auswerten(ram, &wert);
    // Zeigt ein Verweis auf eine noch nicht gelesene Stelle, fehlt dieses Bild.
    if (!fehlend_.empty()) {
        lboard_->state = vorher;
        return luecke() ? Event::Cancel : Event::None;
    }
    if (lboard_->state == vorher) return Event::None;
    switch (lboard_->state) {
        case RC_LBOARD_STATE_STARTED:  return Event::Start;
        case RC_LBOARD_STATE_CANCELED: return Event::Cancel;
        case RC_LBOARD_STATE_TRIGGERED:
            if (outValue) *outValue = wert;
            return Event::Submit;
        default:
            return Event::None;
    }
}

void LeaderboardRuntime::vorlauf(const RamMap& ram) {
    if (!lboard_) return;
    int32_t wert = 0;
    auswerten(ram, &wert);
    rc_reset_lboard(lboard_);
    // Jedes Bild gilt als Beginn, bis alle Adressen bestaetigt sind.
    luecke_ = beendet_ = false;
    if (!fehlend_.empty()) {
        if (benutzt_) priorUnbekannt();
        anfang_ = true;
        return;
    }
    if (!benutzt_) priorUnbekannt();
    else if (!anfang_) priorPruefen();
    anfang_ = false;
    benutzt_ = true;
}

} // namespace rawnes