#include "rc_adressen.h"
#include "rc_internal.h"

static uint32_t groesse_bytes(uint8_t groesse) {
    switch (groesse) {
        case RC_MEMSIZE_24_BITS:
        case RC_MEMSIZE_24_BITS_BE:
            return 3;
        default:
            break;
    }
    switch (rc_memref_shared_size(groesse)) {
        case RC_MEMSIZE_8_BITS:  return 1;
        case RC_MEMSIZE_16_BITS: return 2;
        default:                 return 4;
    }
}

static void operand_pruefen(const rc_operand_t* op, const rc_memref_t* m, uint32_t* bytes) {
    if (rc_operand_type_is_memref(op->type) && op->value.memref == m) {
        const uint32_t n = groesse_bytes(op->size);
        if (n > *bytes) *bytes = n;
    }
}

static void condsets_pruefen(const rc_condset_t* s, const rc_memref_t* m, uint32_t* bytes) {
    for (; s; s = s->next) {
        const rc_condition_t* c;
        for (c = s->conditions; c; c = c->next) {
            operand_pruefen(&c->operand1, m, bytes);
            operand_pruefen(&c->operand2, m, bytes);
        }
    }
}

static void trigger_pruefen(const rc_trigger_t* t, const rc_memref_t* m, uint32_t* bytes) {
    condsets_pruefen(t->requirement, m, bytes);
    condsets_pruefen(t->alternative, m, bytes);
}

static void melden(rc_memrefs_t* refs, const rc_trigger_t* const* trigger, int anzahl,
                   const rc_value_t* wert, rawnes_adresse_fn fn, void* ud) {
    const rc_memref_list_t* l;
    for (l = &refs->memrefs; l; l = l->next) {
        uint32_t i;
        for (i = 0; i < l->count; ++i) {
            const rc_memref_t* m = &l->items[i];
            const rc_modified_memref_list_t* ml;
            uint32_t bytes = 0, gelesen;
            int k;
            if (m->value.type == RC_VALUE_TYPE_NONE) continue;
            gelesen = groesse_bytes(rc_memref_shared_size(m->value.size));
            for (k = 0; k < anzahl; ++k) trigger_pruefen(trigger[k], m, &bytes);
            if (wert) condsets_pruefen(wert->conditions, m, &bytes);
            for (ml = &refs->modified_memrefs; ml; ml = ml->next) {
                uint32_t j;
                for (j = 0; j < ml->count; ++j) {
                    operand_pruefen(&ml->items[j].parent, m, &bytes);
                    operand_pruefen(&ml->items[j].modifier, m, &bytes);
                }
            }
            if (bytes == 0 || bytes > gelesen) bytes = gelesen;
            fn(m->address, bytes, gelesen, ud);
        }
    }
}

void rawnes_trigger_adressen(rc_trigger_t* t, rawnes_adresse_fn fn, void* ud) {
    const rc_trigger_t* alle[1];
    if (!t || !t->has_memrefs) return;
    alle[0] = t;
    melden(&((rc_trigger_with_memrefs_t*)t)->memrefs, alle, 1, 0, fn, ud);
}

void rawnes_lboard_adressen(rc_lboard_t* lb, rawnes_adresse_fn fn, void* ud) {
    const rc_trigger_t* alle[3];
    if (!lb || !lb->has_memrefs) return;
    alle[0] = &lb->start;
    alle[1] = &lb->cancel;
    alle[2] = &lb->submit;
    melden(&((rc_lboard_with_memrefs_t*)lb)->memrefs, alle, 3, &lb->value, fn, ud);
}

static void prior_operand(const rc_operand_t* op, rawnes_prior_fn fn, void* ud) {
    if (op->type == RC_OPERAND_PRIOR) fn(&op->value.memref->value, ud);
}

static void prior_condsets(const rc_condset_t* s, rawnes_prior_fn fn, void* ud) {
    for (; s; s = s->next) {
        const rc_condition_t* c;
        for (c = s->conditions; c; c = c->next) {
            prior_operand(&c->operand1, fn, ud);
            prior_operand(&c->operand2, fn, ud);
        }
    }
}

static void prior_verrechnet(const rc_memrefs_t* refs, rawnes_prior_fn fn, void* ud) {
    const rc_modified_memref_list_t* l = &refs->modified_memrefs;
    for (; l; l = l->next) {
        uint32_t i;
        for (i = 0; i < l->count; ++i) {
            prior_operand(&l->items[i].parent, fn, ud);
            prior_operand(&l->items[i].modifier, fn, ud);
        }
    }
}

void rawnes_prior_werte(rc_trigger_t* t, rawnes_prior_fn fn, void* ud) {
    prior_condsets(t->requirement, fn, ud);
    prior_condsets(t->alternative, fn, ud);
    if (t->has_memrefs) prior_verrechnet(&((rc_trigger_with_memrefs_t*)t)->memrefs, fn, ud);
}

void rawnes_lboard_prior_werte(rc_lboard_t* lb, rawnes_prior_fn fn, void* ud) {
    const rc_trigger_t* alle[3];
    int k;
    alle[0] = &lb->start;
    alle[1] = &lb->cancel;
    alle[2] = &lb->submit;
    for (k = 0; k < 3; ++k) {
        prior_condsets(alle[k]->requirement, fn, ud);
        prior_condsets(alle[k]->alternative, fn, ud);
    }
    prior_condsets(lb->value.conditions, fn, ud);
    if (lb->has_memrefs) prior_verrechnet(&((rc_lboard_with_memrefs_t*)lb)->memrefs, fn, ud);
}

void rawnes_treffer_loeschen(rc_trigger_t* t) {
    rc_condset_t* s;
    if (t->requirement) rc_reset_condset(t->requirement);
    for (s = t->alternative; s; s = s->next) rc_reset_condset(s);
    t->has_hits = 0;
}