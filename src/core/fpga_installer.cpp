#include "fpga_installer.h"
#include "Md5.h"
#include "mapper_usb.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace rawnes {
namespace {

std::string fileHash(const std::string& path) {
    // Ueber fs::path: ein std::string-Pfad wuerde als ANSI geoeffnet, die
    // Pfade sind aber UTF-8 (Umlaute im Pfad schlugen sonst fehl).
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return {};
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)),
                              std::istreambuf_iterator<char>());
    return md5Hex(data);
}

// Karte im Kartenleser. MapperUsb nennt die Dateien EDN8/MAPS/..., hier liegt
// dieser Ordner unter mapsDir.
class DateiKarte : public Kartenzugriff {
public:
    explicit DateiKarte(const std::string& mapsDir) : maps_(fs::u8path(mapsDir)) {}

    fs::path pfad(const std::string& p) const {
        const std::string vorne = MapperUsb::kOrdner;
        return p.size() > vorne.size() ? maps_ / fs::u8path(p.substr(vorne.size() + 1)) : maps_;
    }
    int liste(const std::string& p, std::vector<Eintrag>& aus) override {
        aus.clear();
        std::error_code ec;
        fs::directory_iterator it(pfad(p), ec);
        if (ec) return 5;
        for (; it != fs::directory_iterator(); it.increment(ec)) {
            if (ec) return 1;
            Eintrag e;
            e.name = it->path().filename().u8string();
            std::error_code ec2;
            e.ordner = it->is_directory(ec2);
            if (!e.ordner) e.groesse = (uint32_t)it->file_size(ec2);
            if (ec2) return 1;
            aus.push_back(std::move(e));
        }
        return ec ? 1 : 0;
    }
    int ordnerAnlegen(const std::string& p) override {
        std::error_code ec;
        fs::create_directories(pfad(p), ec);
        return fs::is_directory(pfad(p), ec) ? 0 : 1;
    }
    int lesen(const std::string& p, uint32_t groesse, KernDaten& aus) override {
        std::ifstream f(pfad(p), std::ios::binary);
        if (!f) return 4;
        aus.resize(groesse);
        f.read(reinterpret_cast<char*>(aus.data()), (std::streamsize)groesse);
        aus.resize((size_t)f.gcount());
        return f.bad() ? 1 : 0;
    }
    int schreiben(const std::string& p, const KernDaten& daten) override {
        // Schreibgeschuetzte Dateien sind auf SD-Karten nicht unueblich.
        std::error_code ec;
        fs::permissions(pfad(p), fs::perms::owner_write, fs::perm_options::add, ec);
        std::ofstream f(pfad(p), std::ios::binary | std::ios::trunc);
        if (!f) return 1;
        f.write(reinterpret_cast<const char*>(daten.data()), (std::streamsize)daten.size());
        f.close();
        return f ? 0 : 1;
    }

private:
    fs::path maps_;
};

KernSatz ladeKerne(const std::string& coresDir) {
    KernSatz satz;
    for (const auto& f : FpgaInstaller::coreFiles()) {
        std::ifstream i(fs::u8path(coresDir) / f, std::ios::binary);
        if (i) satz[f] = KernDaten((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
    }
    return satz;
}

// Datum uebernehmen: sonst zeigt der Explorer bei einem zurueckgeholten
// Original das heutige Datum. Misslingt das, stimmt der Inhalt trotzdem.
void datumWie(const fs::path& ziel, fs::file_time_type zeit) {
    std::error_code ec;
    fs::last_write_time(ziel, zeit, ec);
}

} // namespace

const std::vector<std::string>& FpgaInstaller::coreFiles() {
    static const std::vector<std::string> files = {
        "000.RBF", "001.RBF", "004.RBF", "005.RBF", "021.RBF"};
    return files;
}

FpgaInstaller::FpgaInstaller(std::string coresDir) : coresDir_(std::move(coresDir)) {}

bool FpgaInstaller::coresAvailable() const {
    if (!fs::is_directory(coresDir_)) return false;
    for (const auto& f : coreFiles()) {
        if (!fs::is_regular_file(fs::path(coresDir_) / f)) return false;
    }
    return true;
}

std::string FpgaInstaller::mapsDirFromSd(const std::string& sdRoot) {
    fs::path edn8 = fs::path(sdRoot) / "EDN8";
    if (!fs::is_directory(edn8)) return {};
    fs::path maps = edn8 / "MAPS";
    if (!fs::is_directory(maps)) return {};
    return maps.string();
}

std::vector<std::string> FpgaInstaller::coresNeedInstall(const std::string& mapsDir) const {
    std::vector<std::string> noetig;
    for (const auto& f : coreFiles()) {
        fs::path quelle = fs::path(coresDir_) / f;
        fs::path ziel = fs::path(mapsDir) / f;
        if (!fs::is_regular_file(ziel)) {
            noetig.push_back(f);
        } else if (fileHash(quelle.string()) != fileHash(ziel.string())) {
            noetig.push_back(f);
        }
    }
    return noetig;
}

std::vector<std::string> FpgaInstaller::filesToBackup(
    const std::string& mapsDir, const std::vector<std::string>& files) const {
    DateiKarte karte(mapsDir);
    const KernSatz kerne = ladeKerne(coresDir_);
    std::vector<std::string> result;
    for (const auto& f : MapperUsb(karte, kerne).pruefen().zuSichern)
        if (std::find(files.begin(), files.end(), f) != files.end()) result.push_back(f);
    return result;
}

FpgaInstaller::InstallResult FpgaInstaller::installCores(
    const std::string& mapsDir, const std::vector<std::string>& files) {
    InstallResult res;
    DateiKarte karte(mapsDir);
    const KernSatz kerne = ladeKerne(coresDir_);
    const fs::path maps = fs::u8path(mapsDir);

    std::vector<std::pair<std::string, fs::file_time_type>> daten;
    for (const auto& f : filesToBackup(mapsDir, files)) {
        std::error_code ec;
        const auto zeit = fs::last_write_time(maps / f, ec);
        if (!ec) daten.push_back({f, zeit});
    }
    const MapperErgebnis e = MapperUsb(karte, kerne).einrichten(files);
    res.backedUp = e.gesichert;
    res.installed = (int)e.fertig.size();
    res.errors = e.fehler;
    if (e.leitungsfehler && res.errors.empty()) res.errors = files;
    for (const auto& d : daten)
        if (std::find(e.fertig.begin(), e.fertig.end(), d.first) != e.fertig.end())
            datumWie(maps / kBackupSubdir / d.first, d.second);
    return res;
}

std::vector<std::string> FpgaInstaller::backedUpFilesAvailable(const std::string& mapsDir) const {
    DateiKarte karte(mapsDir);
    const KernSatz kerne = ladeKerne(coresDir_);
    return MapperUsb(karte, kerne).pruefen().gesichert;
}

std::vector<std::string> FpgaInstaller::restorable(const std::string& mapsDir) const {
    DateiKarte karte(mapsDir);
    const KernSatz kerne = ladeKerne(coresDir_);
    return MapperUsb(karte, kerne).pruefen().zurueck;
}

FpgaInstaller::RestoreResult FpgaInstaller::restoreOriginals(
    const std::string& mapsDir, const std::vector<std::string>& files) {
    RestoreResult res;
    DateiKarte karte(mapsDir);
    const KernSatz kerne = ladeKerne(coresDir_);
    const fs::path maps = fs::u8path(mapsDir);
    const MapperErgebnis e = MapperUsb(karte, kerne).zurueckholen(files);
    res.restored = (int)e.fertig.size();
    res.errors = e.fehler;
    if (e.leitungsfehler && res.errors.empty()) res.errors = files;
    for (const auto& f : e.fertig) {
        std::error_code ec;
        const auto zeit = fs::last_write_time(maps / kBackupSubdir / f, ec);
        if (!ec) datumWie(maps / f, zeit);
    }
    return res;
}

bool FpgaInstaller::hasBackup(const std::string& mapsDir) const {
    return !backedUpFilesAvailable(mapsDir).empty();
}

} // namespace rawnes
