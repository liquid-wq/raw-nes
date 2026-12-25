// Selbsttest der Kernschicht. Konsolenprogramm, kein Fenster, kein Geraet,
// kein Netz. Prueft, was ohne EverDrive und ohne RA-Zugang pruefbar ist --
// darunter ausdruecklich Pfade mit Umlauten.
//
// Aufruf: selbsttest.exe   (Rueckgabe 0 = alles gruen)

#include "ConditionEngine.h"
#include "Md5.h"
#include "Plausibel.h"
#include "RomIndex.h"
#include "ed_protocol.h"
#include "fpga_installer.h"
#include "json.h"
#include "mapper_usb.h"
#include "ra_cache.h"
#include "ra_client.h"

#include "miniz.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_fehler = 0;
int g_ok = 0;

void Pruefe(bool bedingung, const char* was) {
    if (bedingung) {
        ++g_ok;
        std::printf("  ok    %s\n", was);
    } else {
        ++g_fehler;
        std::printf("  FEHLER %s\n", was);
    }
}

std::vector<uint8_t> InesRom(uint8_t mapper, uint8_t prg16k, uint8_t chr8k, uint8_t reset0) {
    std::vector<uint8_t> d(16 + (size_t)prg16k * 16384 + (size_t)chr8k * 8192, 0);
    d[0] = 'N'; d[1] = 'E'; d[2] = 'S'; d[3] = 0x1A;
    d[4] = prg16k;
    d[5] = chr8k;
    d[6] = (uint8_t)((mapper & 0x0F) << 4);
    d[7] = (uint8_t)(mapper & 0xF0);
    const size_t prgEnde = 16 + (size_t)prg16k * 16384;
    // Vektoren NMI/RESET/IRQ am Ende des PRG
    d[prgEnde - 6] = 0x10; d[prgEnde - 5] = 0xC0;
    d[prgEnde - 4] = reset0; d[prgEnde - 3] = 0xC0;
    d[prgEnde - 2] = 0x20; d[prgEnde - 1] = 0xC0;
    for (size_t i = 16; i < prgEnde - 6; ++i) d[i] = (uint8_t)(i * 7);
    return d;
}

void Schreibe(const fs::path& p, const std::vector<uint8_t>& d) {
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(d.data()), (std::streamsize)d.size());
}

}  // namespace

int main() {
    std::printf("RAW-NES Selbsttest der Kernschicht\n\n");

    std::printf("MD5 (RFC 1321)\n");
    Pruefe(rawnes::md5Hex(std::string("")) == "d41d8cd98f00b204e9800998ecf8427e", "md5(\"\")");
    Pruefe(rawnes::md5Hex(std::string("abc")) == "900150983cd24fb0d6963f7d28e17f72", "md5(\"abc\")");
    Pruefe(rawnes::md5Hex(std::string("The quick brown fox jumps over the lazy dog")) ==
               "9e107d9d372bb6826bd81d3542a419d6", "md5(quick brown fox)");

    std::printf("\nEverDrive-Protokoll (little-endian)\n");
    {
        const auto p = ed_build_memrd_packet(0x1808810, 1);
        const std::vector<uint8_t> soll = {0x2B, 0xD4, 0x19, 0xE6, 0x10, 0x88, 0x80, 0x01,
                                           0x01, 0x00, 0x00, 0x00, 0x00};
        Pruefe(p == soll, "memrd-Paket 0x1808810, 1 Byte");
        const auto s = ed_cmd(CMD_STATUS);
        Pruefe(s.size() == 4 && s[2] == 0x10 && s[3] == 0xEF, "Status-Kommando");
    }

    std::printf("\nSpiel oder EverDrive-Menue (Mapper-Einstellung 0x1800020)\n");
    {
        // Nach "Exit Game" im Ingame-Menue laeuft das EverDrive-Menue im
        // geladenen Kern weiter; die Build-Kennung allein erkennt das nicht.
        // Byte 0 = Mapper (unten), Byte 2 Bits 7-4 = Mapper (oben),
        // Byte 7 Bit 7 = Freigabe (ct_unlock).
        const std::vector<uint8_t> spiel   = {0x04, 0x03, 0x05, 0, 0, 0, 0, 0x82};
        const std::vector<uint8_t> menue   = {0xFF, 0x03, 0x05, 0, 0, 0, 0, 0x82};
        const std::vector<uint8_t> gesperrt = {0x04, 0x03, 0x05, 0, 0, 0, 0, 0x02};
        const std::vector<uint8_t> hoch    = {0xFF, 0x03, 0x15, 0, 0, 0, 0, 0x82};   // Mapper 511
        Pruefe(!rawnes::everDriveMenue(spiel), "Mapper 4 mit Freigabe = Spiel");
        Pruefe(rawnes::everDriveMenue(menue), "Mapper 255 = EverDrive-Menue (Exit Game)");
        Pruefe(rawnes::everDriveMenue(gesperrt), "ohne Freigabe-Bit = EverDrive-Menue");
        Pruefe(!rawnes::everDriveMenue(hoch), "Mapper 511 ist nicht 255");
        Pruefe(!rawnes::everDriveMenue({0xFF, 0x03}), "unvollstaendig gelesen = unbekannt, kein Abbruch");
    // Gehoert die gestartete Datei zum laufenden Spiel?
    {
        std::vector<uint8_t> d(16 + 256 * 1024, 0xEA);   // Mapper 5, 256 KB PRG
        d[4] = 16; d[5] = 16; d[6] = 0x50; d[7] = 0x00;
        const uint8_t v[6] = {0x5F, 0xE1, 0x00, 0xE0, 0x90, 0xE2};
        for (int i = 0; i < 6; ++i) d[d.size() - 6 + i] = v[i];
        Pruefe(rawnes::dateiLaeuft(d, {0x5F, 0xE1, 0x00, 0xE0, 0x90, 0xE2}, 5, 5), "Spiel laeuft: Datei erkannt");
        Pruefe(rawnes::dateiLaeuft(d, {0x00, 0x00, 0x00, 0xE0, 0x00, 0x00}, 5, 5), "direkt nach dem Start: Datei erkannt");
        Pruefe(!rawnes::dateiLaeuft(d, {0x00, 0x00, 0x00, 0xE0, 0x00, 0x00}, 4, 5), "anderer Mapper = andere Datei");
        Pruefe(!rawnes::dateiLaeuft(d, {0x00, 0x00, 0x00, 0xE0, 0x00, 0x00}, 5, 4), "andere Groesse = andere Datei");
        Pruefe(!rawnes::dateiLaeuft(d, {0x00, 0x00, 0x40, 0xFF, 0x00, 0x00}, 5, 5), "andere Reset-Adresse = andere Datei");
        Pruefe(!rawnes::dateiLaeuft(d, {0x11, 0xC0, 0x00, 0xE0, 0x00, 0x00}, 5, 5), "andere NMI-Adresse = andere Datei");
        Pruefe(!rawnes::dateiLaeuft(d, {0x00, 0x00, 0x00, 0xE0, 0x00, 0x00}, -1, -1), "Einstellung nicht lesbar = weiter pruefen");
        Pruefe(!rawnes::dateiLaeuft(d, {0, 0, 0, 0, 0, 0}, 5, 5), "noch nichts gelesen = weiter pruefen");
    }
    Pruefe(rawnes::nochmalErkennen(true, false, 1), "passt nicht = erst noch einmal pruefen");
    Pruefe(!rawnes::nochmalErkennen(true, false, 4), "nach vier Versuchen nach der Datei fragen");
    Pruefe(!rawnes::nochmalErkennen(true, true, 1), "Spiel gefunden = fertig");
    Pruefe(!rawnes::nochmalErkennen(false, false, 1), "anderer Grund = sofort fragen wie bisher");
        // Die Pruefung der Build-Kennung allein haelt den Menue-Fall fuer
        // plausibel; deshalb wird zusaetzlich die Mapper-Einstellung gelesen.
        Pruefe(rawnes::unplausibelGrund(12, 12, rawnes::RamMap{{0x10, 1}, {0x11, 2}, {0x12, 3}, {0x13, 4}}).empty(),
               "Build-Kennung allein erkennt das Menue nicht");
    }

    std::printf("\nBedingungsauswertung\n");
    {
        // Leere Kerngruppe: eine von zwei Alternativen genuegt.
        const auto a1 = rawnes::collectAddresses({{"1", "0xH0010=5"}})[0];
        const auto a2 = rawnes::collectAddresses({{"1", "0xH0011=7"}})[0];
        const rawnes::RamMap nichts{{a1, 0}, {a2, 0}}, erste{{a1, 5}, {a2, 0}}, zweite{{a1, 0}, {a2, 7}};
        rawnes::AchievementRuntime x("S0xH0010=5S0xH0011=7"), y("S0xH0010=5S0xH0011=7"), z("S0xH0010=5S0xH0011=7"),
            kern("0xH0010=5S0xH0011=7");
        Pruefe(!x.unsupported() && !x.update(nichts, &nichts), "leere Kerngruppe: keine Alternative, kein Ausloesen");
        Pruefe(!y.update(nichts, &nichts) && y.update(erste, &nichts), "leere Kerngruppe: erste Alternative allein loest aus");
        Pruefe(!z.update(nichts, &nichts) && z.update(zweite, &nichts), "leere Kerngruppe: zweite Alternative allein loest aus");
        Pruefe(!kern.update(nichts, &nichts) && !kern.update(erste, &nichts), "belegte Kerngruppe: ohne Alternative kein Ausloesen");
        Pruefe(rawnes::AchievementRuntime("").unsupported(), "leere Bedingung bleibt nicht unterstuetzt");
    }
    {
        rawnes::AchievementRuntime rt("0xH0010=5");
        rawnes::RamMap prev{{0x10, 0}}, ram{{0x10, 0}};
        Pruefe(!rt.unsupported(), "0xH0010=5 wird unterstützt");
        Pruefe(!rt.update(ram, &prev), "feuert nicht bei 0");
        ram[0x10] = 5;
        Pruefe(rt.update(ram, &prev), "feuert bei 5");
    }
    {
        rawnes::AchievementRuntime rt("0xH0010=5.3.");
        rawnes::RamMap ram{{0x10, 5}}, davor{{0x10, 0}};
        rt.update(davor, &davor);
        bool f1 = rt.update(ram, &ram), f2 = rt.update(ram, &ram), f3 = rt.update(ram, &ram);
        Pruefe(!f1 && !f2 && f3, "Hit-Count 3 feuert im dritten Bild");
        auto pr = rt.progress();
        Pruefe(pr.hasProgress && pr.target == 3, "Fortschritt meldet Ziel 3");
    }
    {
        rawnes::AchievementRuntime rt("0xH0010>d0xH0010");
        rawnes::RamMap a{{0x10, 3}}, b{{0x10, 4}};
        rt.update(a, &a);
        Pruefe(rt.update(b, &a), "Delta: Wert gestiegen");
    }
    {
        auto adr = rawnes::collectAddresses({{"1", "0xH0010=5_0xH6000=1"}});
        Pruefe(adr.size() == 2, "collectAddresses findet RAM und WRAM");
    }
    {
        const std::string mem = "0xH0b20=5_0xH0320=5_0xH1b20=5";
        auto adr = rawnes::collectAddresses({{"1", mem}});
        Pruefe(adr.size() == 1 && adr[0] == 0x320, "gespiegelte Adresse wird unter der Grundadresse gelesen");
        rawnes::AchievementRuntime rt(mem);
        rawnes::RamMap a{{0x320, 4}}, b{{0x320, 5}};
        Pruefe(!rt.update(a, &a) && rt.update(b, &a), "gespiegelte Adresse: feuert bei 5");
    }
    {
        const std::string mem = "A:0xH0010*0xH0011_0=12";
        auto adr = rawnes::collectAddresses({{"1", mem}});
        rawnes::AchievementRuntime rt(mem);
        rawnes::RamMap a{{0x10, 3}, {0x11, 3}}, b{{0x10, 3}, {0x11, 4}};
        Pruefe(!rt.unsupported() && adr.size() == 2, "zwei Speicherwerte: unterstuetzt, beide Adressen gelesen");
        Pruefe(!rt.update(a, &a) && rt.update(b, &a), "zwei Speicherwerte: feuert bei 3*4");
    }
    {
        rawnes::AchievementRuntime rt("A:0xH0010/10_0=2");
        rawnes::RamMap a{{0x10, 19}}, b{{0x10, 25}};
        Pruefe(!rt.update(a, &a) && rt.update(b, &a), "Teilen rundet ab");
    }
    {
        rawnes::AchievementRuntime rt("0xH0010=5");
        const rawnes::RamMap fuenf{{0x10, 5}}, null{{0x10, 0}};
        Pruefe(!rt.update(fuenf, &fuenf) && !rt.update(fuenf, &fuenf), "schon beim Start erfuellt: loest nicht aus");
        Pruefe(!rt.update(null, &fuenf) && rt.update(fuenf, &null), "danach neu erfuellt: loest aus");
    }
    {
        // Verweis: $0010 nennt die Stelle, $0020 + Wert ist das Ziel.
        const std::string mem = "I:0xH0010_0xH0020=7";
        const auto adr = rawnes::collectAddresses({{"1", mem}});
        rawnes::AchievementRuntime rt(mem);
        Pruefe(!rt.unsupported() && adr == std::vector<uint32_t>{0x10}, "Verweis: unterstuetzt, Ziel nicht fest");
        rawnes::RamMap ohne{{0x10, 3}}, a{{0x10, 3}, {0x23, 0}}, b{{0x10, 3}, {0x23, 7}}, falsch{{0x10, 3}, {0x20, 7}};
        Pruefe(!rt.update(ohne, &ohne) && rt.fehlende() == std::set<uint32_t>{0x23}, "Verweis: fehlendes Ziel wird genannt");
        Pruefe(!rt.update(falsch, &ohne), "Verweis: Wert an falscher Stelle zaehlt nicht");
        Pruefe(!rt.update(a, &a) && !rt.update(a, &a) && rt.update(b, &a), "Verweis: loest am Ziel aus");
    }
    {
        // Kommt das Ziel neu dazu, ist sein erster Wert keine Aenderung.
        rawnes::AchievementRuntime rt("I:0xH0010_d0xH0020=0_I:0xH0010_0xH0020=7");
        const rawnes::RamMap ohne{{0x10, 3}}, b{{0x10, 3}, {0x23, 7}};
        Pruefe(!rt.update(ohne, &ohne) && !rt.update(b, &ohne) && !rt.update(b, &b), "Verweis: neues Ziel gilt nicht als Aenderung");
    }
    {
        rawnes::AchievementRuntime rt("0xH0010=5.3.");
        const rawnes::RamMap null{{0x10, 0}}, fuenf{{0x10, 5}};
        rt.update(null, &null); rt.update(fuenf, &null); rt.update(fuenf, &fuenf);
        rt.luecke();
        Pruefe(!rt.update(fuenf, &fuenf) && !rt.update(fuenf, &fuenf) && !rt.update(fuenf, &fuenf) && rt.update(fuenf, &fuenf),
               "Bildluecke: Treffer zaehlen von vorn");
    }
    {
        const auto adr = rawnes::collectAddresses({{"1", "0xW07fd=1"}});
        rawnes::AchievementRuntime rt("0xW07fd=1");
        const rawnes::RamMap a{{0x7FD, 0}, {0x7FE, 0}, {0x7FF, 0}}, b{{0x7FD, 1}, {0x7FE, 0}, {0x7FF, 0}};
        Pruefe(adr.size() == 3 && !rt.update(a, &a) && rt.update(b, &a), "Drei-Byte-Wert braucht nur drei Bytes");
    }
    {
        rawnes::LeaderboardRuntime lb(1, "t", "VALUE", "0xH0010=1", "0xH0010=9", "0xH0010=2", "0xH0011*10_0xH0012");
        double wert = 0;
        auto bild = [](uint8_t z, uint8_t x, uint8_t y) { return rawnes::RamMap{{0x10, z}, {0x11, x}, {0x12, y}}; };
        const auto r0 = bild(0, 0, 0), r1 = bild(1, 0, 0), r2 = bild(2, 4, 3);
        using E = rawnes::LeaderboardRuntime::Event;
        Pruefe(!lb.unsupported() && lb.adressen() == std::set<uint32_t>({0x10, 0x11, 0x12}), "Leaderboard: alle Adressen genannt");
        Pruefe(lb.update(r0, &r0, &wert) == E::None && lb.update(r1, &r0, &wert) == E::Start &&
               lb.update(r2, &r1, &wert) == E::Submit && wert == 43, "Leaderboard: Start, Ende, Wert 4*10+3");
        rawnes::LeaderboardRuntime ohne(2, "t", "VALUE", "0xH0010=1", "0xH0010=9", "0xH0010=2", "0xH0011");
        const rawnes::RamMap k0{{0x10, 0}}, k1{{0x10, 1}}, k2{{0x10, 2}};
        ohne.update(k0, &k0, &wert);
        Pruefe(ohne.update(k1, &k0, &wert) == E::None && ohne.update(k2, &k1, &wert) == E::None,
               "Leaderboard: ohne gelesenen Wert keine Meldung");
    }
    std::printf("\nJSON\n");
    {
        Json j = Json::parse("{\"Title\":\"Pok\\u00e9mon\",\"ID\":42,\"x\":[1,2.5,null,true]}");
        Pruefe(j.find("Title") && j.find("Title")->as_string() == "Pok\xC3\xA9mon", "\\u-Escape nach UTF-8");
        Pruefe(j.find("ID") && j.find("ID")->type() == Json::Type::Int && j.find("ID")->as_int() == 42, "Ganzzahl");
        Json r = Json::parse(j.dump());
        Pruefe(r.find("Title") && r.find("Title")->as_string() == "Pok\xC3\xA9mon", "dump/parse-Rundlauf");
    }

    // Pfad mit Umlauten.
    std::error_code ec;
    const fs::path basis = fs::temp_directory_path() / fs::u8path("rawnes_selbsttest_\xC3\xBC\xC3\xA9");
    fs::remove_all(basis, ec);
    fs::create_directories(basis / "roms", ec);

    std::printf("\nROM-Index (Pfad mit Umlauten)\n");
    {
        const auto romA = InesRom(4, 2, 1, 0x00);
        const auto romB = InesRom(1, 1, 0, 0x40);
        Schreibe(basis / "roms" / fs::u8path("Spiel \xC3\x84 (Europe).nes"), romA);

        // ZIP mit der zweiten ROM, ueber den Heap geschrieben (unabhaengig von fopen).
        mz_zip_archive za;
        std::memset(&za, 0, sizeof(za));
        void* puffer = nullptr;
        size_t groesse = 0;
        bool zipOk = mz_zip_writer_init_heap(&za, 0, 0) &&
                     mz_zip_writer_add_mem(&za, "unter/Pok\xC3\xA9mon.nes", romB.data(), romB.size(), MZ_DEFAULT_COMPRESSION) &&
                     mz_zip_writer_finalize_heap_archive(&za, &puffer, &groesse);
        if (zipOk) {
            Schreibe(basis / "roms" / fs::u8path("Archiv \xC3\xB6.zip"),
                     std::vector<uint8_t>((uint8_t*)puffer, (uint8_t*)puffer + groesse));
        }
        mz_zip_writer_end(&za);
        if (puffer) mz_free(puffer);
        Pruefe(zipOk, "Test-ZIP angelegt");

        int skipped = -1;
        const std::string ordner = (basis / "roms").u8string();
        auto idx = rawnes::buildIndex(ordner, &skipped);
        int n = 0;
        for (auto& kv : idx) n += (int)kv.second.size();
        Pruefe(n == 2, ".nes und .nes-in-.zip indexiert");
        Pruefe(skipped == 0, "nichts übersprungen");

        const auto vecA = rawnes::vectorsFromInes(romA);
        auto treffer = vecA ? rawnes::lookup(idx, *vecA) : std::vector<rawnes::RomIndexEntry>{};
        Pruefe(treffer.size() == 1 && treffer[0].mapper == 4 && treffer[0].prg == 2, "Fingerabdruck findet ROM A mit Mapper 4");

        const std::string indexDatei = (basis / "index.json").u8string();
        rawnes::saveIndex(idx, indexDatei);
        auto geladen = rawnes::loadIndex(indexDatei);
        int m = 0;
        for (auto& kv : geladen) m += (int)kv.second.size();
        Pruefe(m == 2, "Index speichern und laden");

        if (!treffer.empty()) {
            const std::string md5 = RaClient::nes_hash(treffer[0].source);
            Pruefe(md5 == rawnes::inesMd5(romA), "nes_hash liest Datei mit Umlaut im Pfad");
        }
        std::string err;
        auto aus = rawnes::extractSingleNesFromArchive((basis / "roms" / fs::u8path("Archiv \xC3\xB6.zip")).u8string(), &err);
        Pruefe(aus == romB, "einzelne ROM aus ZIP mit Umlaut im Namen entpackt");
    }

    std::printf("\nRA-Cache (Pfad mit Umlauten)\n");
    {
        const std::string pfad = (basis / "ra_cache_nes.json").u8string();
        {
            RaCache c(pfad);
            c.gameid_set("abc", Json::integer(7));
            c.save(true);
        }
        RaCache c2(pfad);
        const Json* g = c2.gameid_get("abc");
        Pruefe(g && g->as_int() == 7, "Cache schreiben und wieder lesen");
    }

    std::printf("\nFPGA-Mapper-Installer (Pfad mit Umlauten)\n");
    {
        const fs::path kerne = basis / "cores";
        const fs::path sd = basis / fs::u8path("SD-K\xC3\xA4rte");
        fs::create_directories(kerne, ec);
        fs::create_directories(sd / "EDN8" / "MAPS", ec);
        for (const auto& f : rawnes::FpgaInstaller::coreFiles()) {
            Schreibe(kerne / f, std::vector<uint8_t>(64, (uint8_t)f[1]));
            Schreibe(sd / "EDN8" / "MAPS" / f, std::vector<uint8_t>(32, 0xEE));  // "Original"
        }
        rawnes::FpgaInstaller inst(kerne.u8string());
        Pruefe(inst.coresAvailable(), "Kerne vorhanden");
        const std::string maps = rawnes::FpgaInstaller::mapsDirFromSd(sd.u8string());
        Pruefe(!maps.empty(), "EDN8/MAPS gefunden");
        auto noetig = inst.coresNeedInstall(maps);
        Pruefe(noetig.size() == 5, "alle 5 brauchen Installation");
        auto r = inst.installCores(maps, noetig);
        Pruefe(r.errors.empty() && r.installed == 5 && r.backedUp == 5, "installiert und Originale gesichert");
        Pruefe(inst.coresNeedInstall(maps).empty(), "danach aktuell");
        auto rr = inst.restoreOriginals(maps, inst.backedUpFilesAvailable(maps));
        Pruefe(rr.errors.empty() && rr.restored == 5, "Originale wiederhergestellt");
        Pruefe(inst.coresNeedInstall(maps).size() == 5, "danach wieder Originale auf der Karte");
    }

    // Praxisfall mit den echten Kernen: Auf der Karte liegen bereits
    // RAW-NES-Kerne, nur 004.RBF ist ein aelterer Stand; in ORIG_BACKUP liegen
    // die Krikzz-Originale. Erwartet: nur 004 wird ersetzt, das Backup bleibt
    // unberuehrt (das erste Backup ist das echte Original).
    std::printf("\nFPGA-Mapper, Praxisfall mit den echten Kernen\n");
    {
        const fs::path kerne = fs::u8path(RAWNES_ASSETS) / "cores";
        rawnes::FpgaInstaller inst(kerne.u8string());
        Pruefe(inst.coresAvailable(), "echte Kerne aus assets/cores vorhanden");

        const fs::path maps = basis / "praxis" / "EDN8" / "MAPS";
        fs::create_directories(maps / "ORIG_BACKUP", ec);
        for (const auto& f : rawnes::FpgaInstaller::coreFiles()) {
            fs::copy_file(kerne / f, maps / f, fs::copy_options::overwrite_existing, ec);
            Schreibe(maps / "ORIG_BACKUP" / f, std::vector<uint8_t>(100, 0x4B));  // "Krikzz"
        }
        fs::remove(maps / "004.RBF", ec);
        fs::copy_file(kerne / "001.RBF", maps / "004.RBF", fs::copy_options::overwrite_existing, ec);  // anderer Stand

        const std::string m = rawnes::FpgaInstaller::mapsDirFromSd((basis / "praxis").u8string());
        auto noetig = inst.coresNeedInstall(m);
        Pruefe(noetig.size() == 1 && noetig[0] == "004.RBF", "nur 004.RBF muss ersetzt werden");
        Pruefe(inst.filesToBackup(m, noetig).empty(), "kein neues Backup (Original schon gesichert)");
        auto r = inst.installCores(m, noetig);
        Pruefe(r.errors.empty() && r.installed == 1 && r.backedUp == 0, "004.RBF ersetzt, Backup nicht überschrieben");
        std::ifstream b(maps / "ORIG_BACKUP" / "004.RBF", std::ios::binary);
        std::vector<char> inhalt((std::istreambuf_iterator<char>(b)), std::istreambuf_iterator<char>());
        Pruefe(inhalt.size() == 100 && inhalt[0] == 0x4B, "ORIG_BACKUP/004.RBF ist weiterhin das Original");
        Pruefe(inst.coresNeedInstall(m).empty(), "Karte danach aktuell");
        Pruefe(fs::file_size(maps / "004.RBF", ec) == fs::file_size(fs::path(RAWNES_ASSETS) / "cores" / "004.RBF", ec), "004.RBF auf der Karte ist der eingebaute Stand");
    }

    // Kartenleser: Ohne gelungene Sicherung bleibt das Original stehen.
    std::printf("\nFPGA-Mapper, Sicherung im Kartenleser\n");
    {
        const fs::path kerne = fs::u8path(RAWNES_ASSETS) / "cores";
        rawnes::FpgaInstaller inst(kerne.u8string());
        auto karte = [&](const char* name) {
            const fs::path m = basis / name / "EDN8" / "MAPS";
            fs::create_directories(m, ec);
            for (const auto& f : rawnes::FpgaInstaller::coreFiles()) {
                std::vector<uint8_t> v(140288);
                for (size_t i = 0; i < v.size(); ++i) v[i] = (uint8_t)(i * 7 + f[2]);
                Schreibe(m / f, v);
            }
            return m;
        };
        auto lade = [](const fs::path& p) {
            std::ifstream i(p, std::ios::binary);
            return std::vector<uint8_t>((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
        };
        // Sicherungsordner nicht anlegbar: gleichnamige Datei im Weg
        const fs::path m1 = karte("sperre");
        const auto original = lade(m1 / "004.RBF");
        Schreibe(m1 / "ORIG_BACKUP", std::vector<uint8_t>(5, 1));
        auto r = inst.installCores(m1.u8string(), inst.coresNeedInstall(m1.u8string()));
        Pruefe(!r.errors.empty() && r.installed == 0 && lade(m1 / "004.RBF") == original,
               "Sicherung nicht moeglich: Original bleibt unveraendert");
        // Halbe Sicherung aus einem abgebrochenen Lauf
        const fs::path m2 = karte("halb");
        fs::create_directories(m2 / "ORIG_BACKUP", ec);
        Schreibe(m2 / "ORIG_BACKUP" / "004.RBF", std::vector<uint8_t>(original.begin(), original.begin() + 70000));
        r = inst.installCores(m2.u8string(), inst.coresNeedInstall(m2.u8string()));
        Pruefe(r.errors.empty() && r.installed == 5 && lade(m2 / "ORIG_BACKUP" / "004.RBF") == original,
               "halbe Sicherung zaehlt nicht: Original vollstaendig gesichert");
        // Eigene Mapper ohne Sicherung gelten nicht als Original
        const fs::path m3 = karte("eigene");
        fs::remove(m3 / "004.RBF", ec);
        fs::copy_file(kerne / "001.RBF", m3 / "004.RBF", fs::copy_options::overwrite_existing, ec);
        r = inst.installCores(m3.u8string(), inst.coresNeedInstall(m3.u8string()));
        Pruefe(r.errors.empty() && r.installed == 5 && r.backedUp == 4 && !fs::exists(m3 / "ORIG_BACKUP" / "004.RBF", ec),
               "eigener Mapper wird nicht als Original gesichert");
        // Zurueck: Inhalt und Datum wie vorher
        const fs::path m4 = karte("datum");
        const auto alt = fs::last_write_time(m4 / "000.RBF", ec) - std::chrono::hours(24 * 400);
        fs::last_write_time(m4 / "000.RBF", alt, ec);
        const auto vorher = lade(m4 / "000.RBF");
        inst.installCores(m4.u8string(), inst.coresNeedInstall(m4.u8string()));
        auto rr = inst.restoreOriginals(m4.u8string(), inst.backedUpFilesAvailable(m4.u8string()));
        const auto abstand = fs::last_write_time(m4 / "000.RBF", ec) - alt;
        Pruefe(rr.errors.empty() && rr.restored == 5 && lade(m4 / "000.RBF") == vorher &&
                   abstand < std::chrono::seconds(3) && abstand > -std::chrono::seconds(3),
               "Original zurueck, Inhalt und Datum wie vorher");
    }

    // Mapper ueber USB, geprueft mit einer nachgestellten Karte.
    std::printf("\nFPGA-Mapper ueber USB\n");
    {
        using rawnes::KernDaten;
        struct Karte : rawnes::Kartenzugriff {
            std::map<std::string, KernDaten> d;
            bool ordner = true, sicherung = false;
            std::string verfaelscht;      // dieser Pfad liest sich falsch zurueck
            int abbruchNach = -1;         // so viele Schreibvorgaenge, dann Leitung weg
            int geschrieben = 0;
            int liste(const std::string& p, std::vector<Eintrag>& aus) override {
                aus.clear();
                if (!ordner || (p == rawnes::MapperUsb::kSicherung && !sicherung)) return 5;
                for (const auto& kv : d)
                    if (kv.first.rfind(p + "/", 0) == 0 && kv.first.find('/', p.size() + 1) == std::string::npos)
                        aus.push_back({kv.first.substr(p.size() + 1), (uint32_t)kv.second.size(), false});
                return 0;
            }
            int ordnerAnlegen(const std::string&) override { sicherung = true; return 0; }
            int lesen(const std::string& p, uint32_t n, KernDaten& aus) override {
                if (!d.count(p)) return 4;
                aus = d[p];
                if (aus.size() > n) aus.resize(n);
                if (p == verfaelscht && geschrieben > 0) aus[0] ^= 1;
                return 0;
            }
            int schreiben(const std::string& p, const KernDaten& x) override {
                if (abbruchNach >= 0 && geschrieben >= abbruchNach) return -4;
                ++geschrieben;
                d[p] = x;
                return 0;
            }
        };
        const std::string M = "EDN8/MAPS/", B = "EDN8/MAPS/ORIG_BACKUP/";
        rawnes::KernSatz kerne;
        for (const auto& f : rawnes::FpgaInstaller::coreFiles()) {
            std::ifstream i(fs::u8path(RAWNES_ASSETS) / "cores" / f, std::ios::binary);
            kerne[f] = KernDaten((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
        }
        bool alleEigen = kerne.size() == 5;
        for (const auto& kv : kerne) alleEigen = alleEigen && rawnes::MapperUsb::eigenerKern(kv.second);
        Pruefe(alleEigen, "eingebaute Kerne stehen in der Liste eigener Kerne");

        auto frisch = [&]() {
            Karte k;
            for (const auto& f : rawnes::FpgaInstaller::coreFiles()) k.d[M + f] = KernDaten(140288, (uint8_t)f[1]);
            return k;
        };
        Karte k = frisch();
        const auto vorher = k.d;
        rawnes::MapperUsb u(k, kerne);
        auto b = u.pruefen();
        Pruefe(b.noetig.size() == 5 && b.zuSichern.size() == 5 && b.gesichert.empty(), "neue Karte: 5 noetig, 5 zu sichern");
        auto e = u.einrichten(b.noetig);
        Pruefe(e.fertig.size() == 5 && e.gesichert == 5 && e.fehler.empty() && !e.leitungsfehler, "eingerichtet und gesichert");
        bool gleich = true;
        for (const auto& kv : kerne)
            gleich = gleich && k.d[M + kv.first] == kv.second && k.d[B + kv.first] == vorher.at(M + kv.first);
        Pruefe(gleich, "Kerne und Sicherungen byte-gleich");
        k.geschrieben = 0;
        b = u.pruefen();
        Pruefe(b.noetig.empty() && b.gesichert.size() == 5, "danach aktuell, 5 Originale gesichert");
        e = u.zurueckholen(b.gesichert);
        gleich = e.fertig.size() == 5;
        for (const auto& kv : vorher) gleich = gleich && k.d[kv.first] == kv.second;
        Pruefe(gleich, "Originale byte-gleich zurueck");
        b = u.pruefen();
        e = u.einrichten(b.noetig);
        Pruefe(b.zuSichern.empty() && e.fertig.size() == 5 && e.gesichert == 0, "erneut eingerichtet, Sicherung unveraendert");

        // Eigene Kerne ohne Sicherung: nie als Original sichern oder zurueckholen.
        Karte alt;
        for (const auto& kv : kerne) alt.d[M + kv.first] = kerne.at(kv.first == "000.RBF" ? "001.RBF" : "000.RBF");
        rawnes::MapperUsb ua(alt, kerne);
        b = ua.pruefen();
        e = ua.einrichten(b.noetig);
        Pruefe(b.noetig.size() == 5 && b.zuSichern.empty() && e.fertig.size() == 5 && e.gesichert == 0,
               "fremde Version eigener Kerne: ersetzt, nicht gesichert");
        alt.sicherung = true;
        for (const auto& kv : kerne) alt.d[B + kv.first] = kv.second;
        alt.d[M + "004.RBF"] = KernDaten(137747, 0x22);   // gleiche Groesse wie ein eigener Kern, anderer Inhalt
        b = ua.pruefen();
        Pruefe(b.gesichert.empty(), "eigene Kerne in ORIG_BACKUP gelten nicht als Originale");
        Pruefe(b.zuSichern == std::vector<std::string>{"004.RBF"}, "Original mit gleicher Groesse wird erkannt");

        // Sicherung laesst sich nicht bestaetigen: Original bleibt stehen.
        Karte s = frisch();
        s.verfaelscht = B + "001.RBF";
        rawnes::MapperUsb us(s, kerne);
        e = us.einrichten(rawnes::FpgaInstaller::coreFiles());
        Pruefe(e.fehler == std::vector<std::string>{"001.RBF"} && s.d[M + "001.RBF"] == vorher.at(M + "001.RBF"),
               "Sicherung fehlerhaft: Original bleibt unveraendert");
        // Falsch zurueckgelesener Kern wird gemeldet.
        Karte f = frisch();
        f.verfaelscht = M + "004.RBF";
        rawnes::MapperUsb uf(f, kerne);
        e = uf.einrichten({"004.RBF"});
        Pruefe(e.fertig.empty() && e.fehler.size() == 1, "abweichender Kern wird als Fehler gemeldet");
        // Leitung bricht ab: melden, Wiederholung heilt.
        Karte l = frisch();
        l.abbruchNach = 3;
        rawnes::MapperUsb ul(l, kerne);
        e = ul.einrichten(rawnes::FpgaInstaller::coreFiles());
        Pruefe(e.leitungsfehler && e.fertig.size() == 1, "Abbruch wird gemeldet");
        l.abbruchNach = -1;
        b = ul.pruefen();
        e = ul.einrichten(b.noetig);
        gleich = b.noetig.size() == 4 && e.fehler.empty();
        for (const auto& kv : kerne) gleich = gleich && l.d[M + kv.first] == kv.second && l.d[B + kv.first] == vorher.at(M + kv.first);
        Pruefe(gleich, "Wiederholung nach Abbruch: alles richtig");
        // Beschaedigte Sicherung: beim naechsten Mal neu sichern, die alte bleibt daneben.
        Karte w = frisch();
        w.sicherung = true;
        w.d[B + "005.RBF"] = KernDaten(140288, 0x77);
        rawnes::MapperUsb uw(w, kerne);
        e = uw.einrichten(uw.pruefen().noetig);
        Pruefe(e.fehler.empty() && w.d[B + "005.RBF"] == vorher.at(M + "005.RBF") &&
                   w.d[B + "005_OL1.RBF"] == KernDaten(140288, 0x77),
               "beschaedigte Sicherung wird ersetzt, die alte bleibt daneben");
        Karte o;
        o.ordner = false;
        rawnes::MapperUsb uo(o, kerne);
        Pruefe(uo.pruefen().keinOrdner, "Karte ohne EDN8 wird erkannt");
    }

    fs::remove_all(basis, ec);

    std::printf("\n%d ok, %d Fehler\n", g_ok, g_fehler);
    return g_fehler == 0 ? 0 : 1;
}
