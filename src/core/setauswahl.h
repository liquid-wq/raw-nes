// Auswahl bei sehr grossen Sets: so viele Achievements wie moeglich, deren
// Adressen zusammen in den Bildpuffer passen.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

namespace setauswahl {

// je: Adressen je Achievement. passt(Adressen) prueft eine Zusammenstellung.
// Ergebnis: Nummern der Achievements, die ausgewertet werden, aufsteigend.
template <class Passt>
std::vector<size_t> waehle(const std::vector<std::vector<uint32_t>>& je, Passt passt) {
    std::vector<size_t> folge;
    std::vector<bool> drin(je.size(), false);
    std::set<uint32_t> belegt;
    // Reihenfolge: immer das Achievement mit den wenigsten neuen Adressen.
    for (size_t n = 0; n < je.size(); ++n) {
        size_t best = je.size(), wenig = SIZE_MAX;
        for (size_t i = 0; i < je.size(); ++i) {
            if (drin[i]) continue;
            size_t neu = 0;
            for (uint32_t a : je[i]) neu += !belegt.count(a);
            if (neu < wenig) { wenig = neu; best = i; }
        }
        drin[best] = true;
        belegt.insert(je[best].begin(), je[best].end());
        folge.push_back(best);
    }
    auto geht = [&](size_t n) {
        std::set<uint32_t> s;
        for (size_t i = 0; i < n; ++i) s.insert(je[folge[i]].begin(), je[folge[i]].end());
        return s.empty() || passt(std::vector<uint32_t>(s.begin(), s.end()));
    };
    size_t gut = 0, zuViel = folge.size() + 1;
    while (zuViel - gut > 1) {
        const size_t m = gut + (zuViel - gut) / 2;
        if (geht(m)) gut = m; else zuViel = m;
    }
    folge.resize(gut);
    std::sort(folge.begin(), folge.end());
    return folge;
}

} // namespace setauswahl
