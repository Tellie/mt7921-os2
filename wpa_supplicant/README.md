# WPA3 for wpa_supplicant on OS/2

`wpa3-genmac.patch` adds WPA3-Personal (SAE) and PMF to Paul Smedley's OS/2 port of
wpa_supplicant (github.com/psmedley/wpa_supplicant-os2), GenMAC driver (`driver_genmac.c`).

How it works: the MT7921 driver (v0.55 and later) stops its join after the channel is set
and asks wpa_supplicant for "external authentication", the way Linux full-MAC drivers do.
wpa_supplicant runs the SAE exchange; its frames go through private OIDs 0xFFFFFF40-45
(caps, association IEs, events, frame transmit, SAE status, IGTK). After SAE the driver
associates with wpa_supplicant's own RSN element (AKM SAE, PMF bits) and the 4-way
handshake runs as with WPA2.

The patch also comments out `#include <pcap.h>` (unused) and `CONFIG_PMPRINTF`, and
switches on `CONFIG_SAE` (and SME for the GenMAC driver).

Build (in the wpa_supplicant-os2 tree):

    patch -p1 < wpa3-genmac.patch
    cd wpa_supplicant
    make clean
    make

## Automatic WPA3 (for XWLAN)

`wpa_supplicant.c` (patched) upgrades a WPA-PSK network that has a passphrase to
WPA-PSK + SAE with PMF optional when the AP offers SAE with MFP capability and the
driver does SAE (external auth). wpa_supplicant then prefers SAE, so the XWLAN widget,
which only knows WPA2-PSK, connects with WPA3 on WPA3 / transition routers and with
WPA2 elsewhere. The log shows `Auto WPA3: <bssid> offers SAE, using WPA3-Personal`.

Files to copy into the wpa_supplicant-os2 tree:

    driver_genmac.c  -> src\drivers\driver_genmac.c
    wpa_supplicant.c -> wpa_supplicant\wpa_supplicant.c
