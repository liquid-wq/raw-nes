#include "mapper_usb.h"

#include "Md5.h"
#include "fpga_installer.h"

#include <algorithm>
#include <cctype>

namespace rawnes {
namespace {

// Alle Kerne, die mit RAW-NES verteilt wurden (Groesse, MD5).
struct Eigen { uint32_t groesse; const char* md5; };
constexpr Eigen kEigene[] = {
    {147784, "c19e6a63e81ac84173cfbfec886b9e79"},
    {146824, "5d5261c08405196f7b9d66e183fb1e15"},
    {137747, "f20348ab4c0e43dcfa63125eb1926ee1"},
    {142221, "7648a443b0fbced89fa522918391a6e9"},
    {146686, "0e5baeff229f639f1c16147ad97eee3e"},
    {166963, "08e364c610d3d31b6f0de5ad3a1fee82"},
    {165534, "f625553294f86a97265674f5357f811e"},
    {157649, "63eaed39c65e3943597e2395231e0c68"},
    {158786, "d45452dede8bb3a734a5339814ce8b46"},
    {160078, "3c93bdc496f3322a8a0de12b3a311b4b"},
    {162419, "5c57ccba0ed6e7e706abe324950a3c4f"},
    {164038, "3ecf443af638be0688c488aa41b16ca1"},
    {152209, "955468616c7bf69ef7032467b8e910a4"},
    {149560, "a01d18ec3eef0e26ae597b60a372d3a7"},
    {141305, "4a89ad58db9cba9f724f1e717b5da0da"},
    {145754, "5b6fae64b330d99dc313747cb844492a"},
    {149985, "0880ef02cfce2b5f8668e088bd45512a"},
    {152828, "ca7b3eabc725027587fa6bf681237f91"},
    {149908, "b89fde5cee43d0a4a80cae7273ad31c2"},
    {142438, "3dfc3da7c795994e4f34ff27ccba0d79"},
    {145856, "9d84b79c5b3e1c9c094aa61460e8dfc4"},
    {150483, "b852b080420883139dec83daa03dd321"},
    {153412, "8ab57182ebf9065e7fb318afe515a3cb"},
    {150735, "a9b4a05d8b28e04822ac2bb3ab0307c2"},
    {142751, "c9bab23f7f363506c095ef91623c092d"},
    {146318, "0a73fdd28ac4c01284c58842dbc1cd96"},
    {150457, "b5e9ec4b417c5f665c9abf6d7d898c67"},
    {154360, "4f0f25949ca1725bdb46d589479ea8f2"},
    {152383, "c098a5b390b286872b94b52ed1243e91"},
    {145073, "75043eb2bde0f9afcac18a7e2feca681"},
    {148065, "95552e81d13a00f8d89ebbd9c4999c0f"},
    {152456, "6ce8124ea98b52eaf985203c4c6e9362"},
    {154656, "dbbbd852812a01afaa01c713ec1d1090"},
    {153349, "22b249a75575e2131c48638a5ed02cdb"},
    {145866, "6e23a9c96b0c7e8c581edbae2e5f4be0"},
    {149982, "d38a6a256aeca1852e18b0dede7659a1"},
    {153783, "256a1243ca41d289734bd0c81feb3e20"},
    {155963, "86b1da20980054f18f81c4ac3ad4c80d"},
    {153929, "4a637bcf72d2502e112a67b147c63d87"},
    {145971, "43f85b459d87c6ed0f639e2c6188a8fe"},
    {149362, "56c1cb768bba1c08904835eefddefdd5"},
    {152606, "69b2327926740aef084cceca87894cde"},
    {156454, "962daf159557a034fafd802dae55b166"},
    {153792, "ce397738eea0b91429368d745cec0f89"},
    {146619, "4abe9e3874b14fa057af3bdaf12e1d01"},
    {150506, "59461c279513b0a06e1fc515f23f7994"},
    {154476, "5b0b1d992e277395c623ad16e9a4d26e"},
    {158090, "e84fd6e4a8f02675c7422d5ea8fb725e"},
    {155900, "cb7cdb403053235566b42a2bbfad0100"},
    {149040, "4cb64bb5134e85a3e8073121e9603e44"},
    {151704, "9e65b6e164aa97546660c13b25aad719"},
    {154356, "1443809eda9d2052e529ebb7b4446ac6"},
    {158794, "628b7095310296edf466a1f0cb23f71f"},
    {156541, "1505cde91d295b26ba58138d41f2e201"},
    {147850, "2f0aec42d1bf8e07f475589b3ffbb997"},
    {151900, "9d8893f7c622d8108fc2e7426ab3a9e7"},
    {155315, "fbd8b4da6a96fc424b69a9a10ac6d771"},
    {158290, "753b50b2acee0ad30241d79580fdc652"},
    {157519, "db6be9355b916d73bb64602651af325c"},
    {149598, "226c880896924a4fd9d8f80dd1abff47"},
    {152718, "0f9863d9b579a4c9b877d0f37bf50316"},
    {156630, "6eac8d9249d795ac096323b1c50daa3b"},
};

std::string Klein(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

const Kartenzugriff::Eintrag* Finde(const std::vector<Kartenzugriff::Eintrag>& l, const std::string& name) {
    for (const auto& e : l)
        if (!e.ordner && Klein(e.name) == Klein(name)) return &e;
    return nullptr;
}

}  // namespace

bool MapperUsb::eigeneGroesse(uint32_t groesse) {
    for (const Eigen& e : kEigene) if (e.groesse == groesse) return true;
    return false;
}

bool MapperUsb::eigenerKern(const KernDaten& daten) {
    if (!eigeneGroesse((uint32_t)daten.size())) return false;
    const std::string md5 = Klein(md5Hex(daten));
    for (const Eigen& e : kEigene) if (md5 == e.md5) return true;
    return false;
}

int MapperUsb::istOriginal(const std::string& pfad, uint32_t groesse, const std::string& name, bool& original) {
    original = groesse > 0;
    const auto k = kerne_.find(name);
    // Auch der Anfang eines unserer Kerne (Schreiben abgebrochen) ist kein Original.
    const bool wieKern = k != kerne_.end() && groesse <= k->second.size();
    if (!original || (!wieKern && !eigeneGroesse(groesse))) return 0;   // laenger als unser Kern
    KernDaten d;
    const int c = karte_.lesen(pfad, groesse, d);
    if (c != 0) return c;
    original = !eigenerKern(d) &&
               !(wieKern && d.size() <= k->second.size() && std::equal(d.begin(), d.end(), k->second.begin()));
    return 0;
}

// Schreiben, zuruecklesen, vergleichen; bei Abweichung ein zweiter Versuch.
int MapperUsb::schreibenGeprueft(const std::string& pfad, const KernDaten& daten) {
    int c = 1;
    for (int versuch = 0; versuch < 2; ++versuch) {
        c = karte_.schreiben(pfad, daten);
        if (c < 0) return c;
        if (c != 0) continue;
        KernDaten zurueck;
        c = karte_.lesen(pfad, (uint32_t)daten.size(), zurueck);
        if (c < 0) return c;
        if (c == 0 && zurueck == daten) return 0;
        c = 1;
    }
    return c;
}

int MapperUsb::inSicherung(const std::string& pfad, uint32_t groesse, const std::string& bak, uint32_t bakGroesse,
                           bool& gleich) {
    gleich = false;
    if (groesse > bakGroesse) return 0;
    KernDaten a, b;
    int c = karte_.lesen(pfad, groesse, a);
    if (c == 0) c = karte_.lesen(bak, bakGroesse, b);
    if (c == 0) gleich = a.size() == groesse && b.size() == bakGroesse && std::equal(a.begin(), a.end(), b.begin());
    return c;
}

int MapperUsb::beiseite(const std::string& name, uint32_t groesse, const std::vector<Kartenzugriff::Eintrag>& sicher) {
    KernDaten d;
    int c = karte_.lesen(std::string(kSicherung) + "/" + name, groesse, d);
    if (c != 0) return c;
    for (char n = '1'; n <= '9'; ++n) {
        const std::string ziel = name.substr(0, name.find('.')) + "_OL" + n + ".RBF";
        const std::string pfad = std::string(kSicherung) + "/" + ziel;
        if (const auto* s = Finde(sicher, ziel)) {
            KernDaten da;
            if (s->groesse != d.size()) continue;
            c = karte_.lesen(pfad, s->groesse, da);
            if (c < 0) return c;
            if (c == 0 && da == d) return 0;   // liegt schon dort
            continue;
        }
        return schreibenGeprueft(pfad, d);
    }
    return 1;
}

MapperBefund MapperUsb::pruefen() {
    MapperBefund b;
    std::vector<Kartenzugriff::Eintrag> maps, sicher;
    int c = karte_.liste(kOrdner, maps);
    if (c < 0) { b.leitungsfehler = true; return b; }
    if (c != 0) { b.keinOrdner = true; return b; }
    c = karte_.liste(kSicherung, sicher);
    if (c < 0) { b.leitungsfehler = true; return b; }
    if (c != 0) sicher.clear();

    for (const std::string& f : FpgaInstaller::coreFiles()) {
        const auto k = kerne_.find(f);
        if (k == kerne_.end()) continue;
        const std::string pfad = std::string(kOrdner) + "/" + f;

        bool sicherOriginal = false;
        const auto* s = Finde(sicher, f);
        if (s) {
            if (istOriginal(std::string(kSicherung) + "/" + f, s->groesse, f, sicherOriginal) < 0) {
                b.leitungsfehler = true;
                return b;
            }
            if (sicherOriginal) b.gesichert.push_back(f);
        }

        const auto* da = Finde(maps, f);
        bool aktuell = false;
        if (da && da->groesse == k->second.size()) {
            KernDaten inhalt;
            c = karte_.lesen(pfad, da->groesse, inhalt);
            if (c < 0) { b.leitungsfehler = true; return b; }
            aktuell = c == 0 && inhalt == k->second;
        }
        bool original = false, gleich = false;
        if (da && !aktuell) {
            if (istOriginal(pfad, da->groesse, f, original) < 0) { b.leitungsfehler = true; return b; }
            if (original && sicherOriginal &&
                inSicherung(pfad, da->groesse, std::string(kSicherung) + "/" + f, s->groesse, gleich) < 0) {
                b.leitungsfehler = true;
                return b;
            }
        }
        if (!aktuell) b.noetig.push_back(f);
        if (original && !gleich) b.zuSichern.push_back(f);
        if (sicherOriginal && (!original || (gleich && da->groesse < s->groesse))) b.zurueck.push_back(f);
    }
    return b;
}

MapperErgebnis MapperUsb::einrichten(const std::vector<std::string>& dateien) {
    MapperErgebnis r;
    std::vector<Kartenzugriff::Eintrag> maps, sicher;
    if (karte_.liste(kOrdner, maps) != 0) { r.leitungsfehler = true; return r; }
    int c = karte_.liste(kSicherung, sicher);
    if (c < 0) { r.leitungsfehler = true; return r; }
    bool ordnerDa = c == 0;
    if (!ordnerDa) sicher.clear();

    for (const std::string& f : dateien) {
        const auto k = kerne_.find(f);
        if (k == kerne_.end()) { r.fehler.push_back(f); continue; }
        const std::string pfad = std::string(kOrdner) + "/" + f;
        const std::string bak = std::string(kSicherung) + "/" + f;

        if (const auto* da = Finde(maps, f)) {
            bool original = false, hatSicherung = false;
            c = istOriginal(pfad, da->groesse, f, original);
            if (c == 0 && original)
                if (const auto* s = Finde(sicher, f)) {
                    bool fremd = false;
                    c = istOriginal(bak, s->groesse, f, fremd);
                    if (c == 0 && fremd) c = inSicherung(pfad, da->groesse, bak, s->groesse, hatSicherung);
                    // Abweichend (beschaedigt oder von einer anderen EverDrive-Software): behalten, neu sichern
                    if (c == 0 && fremd && !hatSicherung) c = beiseite(f, s->groesse, sicher);
                }
            if (c < 0) { r.leitungsfehler = true; return r; }
            if (c != 0) { r.fehler.push_back(f); continue; }
            if (original && !hatSicherung) {
                if (!ordnerDa) {
                    c = karte_.ordnerAnlegen(kSicherung);
                    if (c < 0) { r.leitungsfehler = true; return r; }
                    ordnerDa = c == 0 || c == 8;   // 8 = gibt es schon
                }
                KernDaten alt;
                c = ordnerDa ? karte_.lesen(pfad, da->groesse, alt) : 1;
                if (c == 0 && alt.size() != da->groesse) c = 1;
                if (c == 0) c = schreibenGeprueft(bak, alt);
                if (c < 0) { r.leitungsfehler = true; return r; }
                if (c != 0) { r.fehler.push_back(f); continue; }
                ++r.gesichert;
            }
        }
        c = schreibenGeprueft(pfad, k->second);
        if (c < 0) { r.fehler.push_back(f); r.leitungsfehler = true; return r; }
        if (c == 0) r.fertig.push_back(f); else r.fehler.push_back(f);
    }
    return r;
}

MapperErgebnis MapperUsb::zurueckholen(const std::vector<std::string>& dateien) {
    MapperErgebnis r;
    std::vector<Kartenzugriff::Eintrag> sicher;
    if (karte_.liste(kSicherung, sicher) != 0) { r.leitungsfehler = true; return r; }
    for (const std::string& f : dateien) {
        const std::string bak = std::string(kSicherung) + "/" + f;
        const auto* s = Finde(sicher, f);
        bool original = false;
        int c = s ? istOriginal(bak, s->groesse, f, original) : 1;
        if (c == 0 && !original) c = 1;
        KernDaten d;
        if (c == 0) c = karte_.lesen(bak, s->groesse, d);
        if (c == 0 && d.size() != s->groesse) c = 1;
        if (c == 0) c = schreibenGeprueft(std::string(kOrdner) + "/" + f, d);
        if (c < 0) { r.fehler.push_back(f); r.leitungsfehler = true; return r; }
        if (c == 0) r.fertig.push_back(f); else r.fehler.push_back(f);
    }
    return r;
}

}  // namespace rawnes