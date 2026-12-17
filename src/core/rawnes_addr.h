#pragma once
#include <cstdint>

// Adressen im PiBus-Adressraum des EverDrive N8 PRO, RAW-NES-spezifisch
// (ce_snoop-Fenster von rawnes_snoop.sv, ce_cfg-Register aus sys_cfg.sv).
namespace RawnesAddr {
    // Lage des Snoop-Fensters: Standard 0x1808000. Beim Verbinden werden
    // beide Adressen probiert (0x1808000 zuerst, dann 0x1804000), jeweils
    // das Build-Register gelesen und die Adresse mit dem erwarteten Build
    // behalten. Passt keine (z. B. aeltere FPGA-Firmware ohne diesen
    // Build), bleibt es beim Standard. kSnoopBase ist daher nur der
    // Standardwert; die Auswahl passiert zur Laufzeit in
    // MonitorWorker::connectToDevice() (snoopBase_).
    constexpr uint32_t kSnoopBase = 0x1808000;
    constexpr uint32_t kSnoopBaseAlt = 0x1804000; // zweiter Kandidat beim Probing
    constexpr uint32_t kRamMirrorSize = 0x0800;   // 2 KB, NES-RAM $0000-$07FF, 1:1 gespiegelt
    constexpr uint32_t kBuildOffset = 0x0810;
    constexpr uint32_t kResetCtrOffset = 0x0811;
    constexpr uint32_t kSstStatusOffset = 0x0812; // Bit0=live sst.act, Bit1=sst_seen seit Reset
    constexpr int kFpgaBuildExpected = 12;   // 12 = mit Bildpuffer (11 wird weiter angenommen, ohne Bildpuffer)

    // ce_cfg (Live-Register-Bank, sys_cfg.sv scfg[16]). ACHTUNG: nicht mit
    // der MapConfig-Adresse 0x1800000 verwechseln -- das hier ist die
    // richtige.
    constexpr uint32_t kCfgBase = 0x1800020;
    constexpr uint32_t kCtrlByteOffset = 7;       // scfg[7]
    constexpr uint8_t kCtSsOnBit = 0x02;          // Bit1: Savestates/"In Game Menu"
    constexpr uint8_t kCtGgOnBit = 0x04;          // Bit2: Cheats
}
