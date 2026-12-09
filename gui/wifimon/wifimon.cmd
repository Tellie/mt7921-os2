/* wifimon.cmd - starts WiFi Monitor with Qt 6.8.5 (H:\usr\qt6-6.8.x).        */
/* Works from any directory (STARTUP.CMD, desktop icon): it goes to its own   */
/* directory first. Parameters are passed on, e.g.:  wifimon -mini            */
parse arg args
parse source . . me
dir = strip(filespec('drive', me) || filespec('path', me), 'T', '\')
call directory dir

qt = 'H:\usr\qt6-6.8.x'
'@set BEGINLIBPATH=' || qt || '\bin;' || qt || '\lib;%BEGINLIBPATH%'
'@set QT_PLUGIN_PATH=' || qt || '\plugins'
'@set LANG=nl_NL'
'@' || dir || '\wifimon.exe' args
exit 0
