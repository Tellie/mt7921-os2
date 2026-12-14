# WiFi Monitor (phase 1 of a new XWLAN)

A Qt 6 program for the mt7921-os2 driver. Phase 1 only *shows* what happens and runs next to
XWLAN without changing anything:

* **Connection**: network, access point, band and channel, WiFi standard (WiFi 6 / 80 MHz /
  streams), security (WPA3-SAE, PMF), IP address, signal, throughput.
* **Networks**: the scan results of wpa_supplicant (or of the driver), with security.
* **Traffic**: download / upload speed over the last 3 minutes (needs driver 0.57: `BYTES` line).
* **Events**: wpa_supplicant's events (connected, disconnected, key renewal, ...).
* **Driver**: the full driver status, with "Save as...".

It talks to wpa_supplicant over its UDP control interface (127.0.0.1:9877, as XWLAN does) and
reads `\DEV\WRND32$`.

Phase 2 (later): profiles, connect/disconnect, DHCP, start at boot - then it replaces XWLAN.

## Build (ArcaOS, Qt 6)

    cd gui\wifimon
    mkdir build
    cd build
    cmake .. -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
    make
    lrelease ..\wifimon_nl.ts -qm wifimon_nl.qm

Put `wifimon_nl.qm` next to `wifimon.exe` for the Dutch user interface.

## Version 0.2

- Icons on the tabs and a WiFi icon in the title bar (it shows the signal strength).
- **Desktop monitor**: a small window on the desktop with network, signal, channel and the
  download/upload speed. Switch it on via *View > Desktop monitor*. Drag it with the left mouse
  button, double-click opens the main window, right-click gives a menu (always on top, hide, exit).
  With the desktop monitor on, closing the main window only hides it.
- `wifimon -mini` starts with only the desktop monitor (handy in the Startup folder).
- `wifimon -lang nl` forces Dutch; normally the language comes from `LANG` (nl_NL).
- Events tab: also shows what the GUI itself sees (state, IP address, change of access point,
  wpa_supplicant found or gone).
- IP address via `ifconfig lanN` when Qt cannot see the OS/2 interface.
- Traffic graph: scale labels no longer cut off at the left.

## Version 0.3

- New tab **System**: PROTOCOL.INI of the boot drive (section headers bold, the MT7921 section
  in blue and scrolled into view) and the TCP/IP settings from `inetcfg -g all`, each with
  *Refresh* and *Save as...*.
- OS/2 icon `wifimon.ico` (16-48 px); `tools/mkicon.py` makes it.

## Version 0.4

- TCP/IP settings as a table from `x:\MPTN\ETC\INETCFG.INI` (written by `inetcfg -g all`):
  current, default, minimum, maximum. Values that differ from the default are bold, parameters
  set with `inetcfg -s` in STARTUP.CMD are marked with `*`.

## Version 0.5 - phase 2: WiFi Monitor can replace XWLAN

*File > Settings > "WiFi Monitor manages the connection"*. Then WiFi Monitor:

- starts wpa_supplicant itself (`-i lanN -c wifimon.conf -C dummy`), right when WiFi Monitor starts,
  without waiting for the XCenter;
- keeps the profiles in its own wpa_supplicant file `wifimon.conf` (next to wifimon.exe by default,
  `update_config=1`, `ap_scan=2`, like XWLAN);
- *Networks* tab: **Connect...** (or double-click) asks the password once and saves the profile;
  WPA2 networks get WPA3 automatically from our patched wpa_supplicant when the router offers it;
- new *Profiles* tab: connect, disconnect, forget;
- runs the DHCP command (default `dhclient %i`) immediately after `CTRL-EVENT-CONNECTED`, and again
  after 60 s if there is still no address;
- menu *Connection*: start/stop wpa_supplicant, reconnect, disconnect, new IP address.

Switch XWLAN off when you use this: two programs must not control wpa_supplicant at the same time.
Start WiFi Monitor early, e.g. in STARTUP.CMD:

    start "WiFi Monitor" /min /c E:\mt7921-os2\gui\wifimon\dist\wifimon.cmd -mini

## Version 0.6 - new look

Sidebar on the left (logo, pages, status window on/off) and pages with blue title bars:

- **Connection**: header with network, "connected since", security and signal bars; sections Radio
  (band, channel with centre, 802.11ax HE80 / streams, Block-Ack, access point), Network and security
  (IP, gateway, MAC, security, PMF), Throughput (bars with peak), Session (duration, MB, frames since
  connecting) and Quality (ACK errors, dropped, interrupts).
- **Networks**: SSID, BSSID, band (+ "ax"), channel, signal bars + dBm, security; the current AP in bold.
- **Statistics**: two speed gauges, the 3-minute graph and counters.
- **Adapter**: device, PCI ID, driver, firmware, MAC, interface; status chips (radio, firmware,
  interrupts, NDIS) and capabilities.
- **Settings** is a page now (Save / Undo changes).
