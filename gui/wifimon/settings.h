// settings.h - WiFi Monitor settings (phase 2: WiFi Monitor manages the connection instead of XWLAN).
// Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QString>

struct AppSettings {
    bool    manage = false;        // WiFi Monitor starts wpa_supplicant and DHCP (XWLAN off!)
    bool    autoStart = true;      // start wpa_supplicant when WiFi Monitor starts
    bool    dhcp = true;           // run the DHCP command after CTRL-EVENT-CONNECTED
    QString supplicant;            // full path of wpa_supplicant.exe
    QString config;                // wpa_supplicant config file (profiles)
    QString iface;                 // "lan1"; empty = from the driver (LANNUM=)
    QString dhcpCmd;               // e.g. "dhclient %i"  (%i = interface)
    int     suppWindow = 1;        // wpa_supplicant window: 0 none, 1 minimized, 2 normal
    QString extraArgs;             // extra wpa_supplicant options, e.g. "-dd -f C:\wpa.log"

    static AppSettings load();
    void save() const;
    static QString guessSupplicant();   // XWLAN's copy, then PATH
};
