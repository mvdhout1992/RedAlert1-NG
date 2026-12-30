#ifndef CRASHREPORT_H
#define CRASHREPORT_H

/*
** Crash reports. If the game crashes, this saves a crash dump in the user folder and tells the player where the crash
** was. With GenerateMemoryDump=yes in the [Options] section of the settings, it also saves all memory of the game.
**
** Only Windows has this. On other systems the operating system deals with crashes.
*/
#if defined(_WIN32) && !defined(REMASTER_BUILD)
void Install_Crash_Handler(void);
#else
inline void Install_Crash_Handler(void)
{
}
#endif

#endif
