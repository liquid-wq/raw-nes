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

AchievementRuntime::AchievementRuntime(const std::string& memaddr) {
    trigger_ = TriggerLesen(memaddr, puffer_);
    if (!trigger_) return;
    Sammler s;
    rawnes_trigger_adressen(trigger_, &Sammeln, &s);
    if (s.ausserhalb) { trigger_ = nullptr; return; }
    egal_ = Ueberzaehlig(s);
}

void AchievementRuntime::reset() {
    if (trigger_) rc_reset_trigger(trigger_);
    anfang_ = true;
}

void AchievementRuntime::luecke() {
    if (trigger_) rawnes_treffer_loeschen(trigger_);
    anfang_ = true;
}

int AchievementRuntime::auswerten(const RamMap& ram) {
    fehlend_.clear();
    Lesezugriff z{&ram, &egal_, &fehlend_};
    return rc_evaluate_trigger(trigger_, &Lesen, &z, nullptr);
}

bool AchievementRuntime::update(const RamMap& ram, const RamMap* prev) {
    if (!trigger_) return false;
    const auto vorher = trigger_->state;
    if (anfang_) {
        // Werte erst einmal uebernehmen, sonst gilt der erste Wert als Aenderung.
        auswerten(ram);
        rawnes_treffer_loeschen(trigger_);
        trigger_->state = vorher;
    }
    const bool ausgeloest = auswerten(ram) == RC_TRIGGER_STATE_TRIGGERED;
    const bool unvollstaendig = !fehlend_.empty();
    if (unvollstaendig || anfang_ || !prev) {
        // Ohne vollstaendiges Bild davor waeren Vergleiche mit dem letzten Wert
        // falsch: nichts zaehlen, nichts ausloesen.
        rawnes_treffer_loeschen(trigger_);
        if (unvollstaendig && vorher == RC_TRIGGER_STATE_WAITING) trigger_->state = RC_TRIGGER_STATE_WAITING;
        else if (ausgeloest) trigger_->state = RC_TRIGGER_STATE_ACTIVE;
        anfang_ = unvollstaendig;
        return false;
    }
    return ausgeloest;
}

void AchievementRuntime::vorlauf(const RamMap& ram) {
    if (!trigger_) return;
    const auto vorher = trigger_->state;
    const bool ausgeloest = auswerten(ram) == RC_TRIGGER_STATE_TRIGGERED;
    rawnes_treffer_loeschen(trigger_);
    if (ausgeloest) trigger_->state = RC_TRIGGER_STATE_WAITING;
    else if (!fehlend_.empty()) trigger_->state = vorher;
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
    const std::string mem = "STA:" + startMem + "::CAN:" + cancelMem + "::SUB:" + submitMem + "::VAL:" + valueMem;
    const int n = rc_lboard_size(mem.c_str());
    if (n < 0) return;
    puffer_ = Puffer(n);
    lboard_ = rc_parse_lboard(puffer_.data(), mem.c_str(), nullptr, 0);
    if (!lboard_) return;
    Sammler s;
    rawnes_lboard_adressen(lboard_, &Sammeln, &s);
    if (s.ausserhalb) { lboard_ = nullptr; return; }
    adressen_ = s.noetig;
    egal_ = Ueberzaehlig(s);
}

void LeaderboardRuntime::trefferLoeschen() {
    rawnes_treffer_loeschen(&lboard_->start);
    rawnes_treffer_loeschen(&lboard_->cancel);
    rawnes_treffer_loeschen(&lboard_->submit);
}

void LeaderboardRuntime::reset() {
    if (lboard_) rc_reset_lboard(lboard_);
    anfang_ = true;
}

int LeaderboardRuntime::auswerten(const RamMap& ram, int32_t* wert) {
    fehlend_.clear();
    Lesezugriff z{&ram, &egal_, &fehlend_};
    return rc_evaluate_lboard(lboard_, wert, &Lesen, &z, nullptr);
}

LeaderboardRuntime::Event LeaderboardRuntime::update(const RamMap& ram, const RamMap* prev, double* outValue) {
    if (!lboard_) return Event::None;
    const auto vorher = lboard_->state;
    int32_t wert = 0;
    if (anfang_) {
        auswerten(ram, &wert);
        lboard_->state = vorher;
    }
    auswerten(ram, &wert);
    const bool unvollstaendig = !fehlend_.empty();
    if (unvollstaendig || anfang_ || !prev) {
        trefferLoeschen();
        // Der erste Durchlauf darf nur feststellen, dass die Startbedingung
        // noch nicht erfuellt ist; ein laufender Versuch laeuft weiter.
        if (vorher != RC_LBOARD_STATE_WAITING || unvollstaendig) lboard_->state = vorher;
        anfang_ = unvollstaendig;
        return Event::None;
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
    const auto vorher = lboard_->state;
    int32_t wert = 0;
    auswerten(ram, &wert);
    trefferLoeschen();
    if (!fehlend_.empty()) lboard_->state = vorher;
    else if (lboard_->state != RC_LBOARD_STATE_ACTIVE) lboard_->state = RC_LBOARD_STATE_WAITING;
    anfang_ = !fehlend_.empty();
}

} // namespace rawnes