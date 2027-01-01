#ifndef DIAGLOG_H
#define DIAGLOG_H

/*
** Opt-in local diagnostic log. It is disabled unless [Options] DiagnosticLog=yes is in the
** game's local settings. When enabled it appends startup stages, the scenario basename and
** Windows crash addresses to RA_DIAG.LOG in the user folder. It never records player names,
** addresses, command lines or other secrets.
*/
void Diag_Init_From_Config(void);
void Diag_Log(char const* message);
void Diag_Logf(char const* format, ...);
void Diag_Log_Scenario(char const* scenario);
void Diag_Log_Crash(unsigned long long offset, char const* module_name);

#endif
