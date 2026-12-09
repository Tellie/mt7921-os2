// bootdrive.cpp - the OS/2 boot drive letter (kept apart from Qt because of <os2.h>). GPL-2.0.
#ifdef __OS2__
#define INCL_DOSMISC
#include <os2.h>
#endif

char bootDriveLetter()
{
#ifdef __OS2__
    ULONG d = 3;
    if (DosQuerySysInfo(QSV_BOOT_DRIVE, QSV_BOOT_DRIVE, &d, sizeof(d)) == 0 && d >= 1 && d <= 26)
        return char('A' + d - 1);
#endif
    return 'C';
}
