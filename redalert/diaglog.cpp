#include "function.h"
#include "diaglog.h"
#include "settings.h"
#include "common/paths.h"
#include <stdarg.h>
#include <stdio.h>
#ifdef _WIN32
#include <tchar.h>
#include "common/utf.h"
#define diag_fopen(path, mode) _tfopen(UTF8ToTCHAR(path), UTF8ToTCHAR(mode))
#else
#define diag_fopen(path, mode) fopen(path, mode)
#endif

static bool Diag_Enabled(void)
{
    return Settings.Options.DiagnosticLog;
}

static void Diag_Write(char const* text)
{
    if (!Diag_Enabled() || text == NULL) {
        return;
    }

    std::string const path = Paths.Concatenate_Paths(Paths.User_Path(), "RA_DIAG.LOG");
    FILE* file = diag_fopen(path.c_str(), "a");
    if (file == NULL) {
        return;
    }
    fputs(text, file);
    fputc('\n', file);
    fclose(file);
}

void Diag_Init_From_Config(void)
{
    bool enabled = false;
    CCFileClass file(CONFIG_FILE_NAME);
    if (file.Is_Available()) {
        INIClass ini;
        if (ini.Load(file)) {
            enabled = ini.Get_Bool("Options", "DiagnosticLog", false);
        }
    }
    Settings.Options.DiagnosticLog = enabled;
}

void Diag_Log(char const* message)
{
    if (!Diag_Enabled() || message == NULL) {
        return;
    }
    Diag_Write(message);
}

void Diag_Logf(char const* format, ...)
{
    if (!Diag_Enabled() || format == NULL) {
        return;
    }
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    text[sizeof(text) - 1] = '\0';
    Diag_Write(text);
}

void Diag_Log_Scenario(char const* scenario)
{
    if (!Diag_Enabled()) {
        return;
    }
    if (scenario == NULL) {
        scenario = "";
    }

    char const* base = scenario;
    for (char const* p = scenario; *p != '\0'; ++p) {
        if (*p == '\\' || *p == '/') {
            base = p + 1;
        }
    }

    char clean[128];
    size_t length = 0;
    for (char const* p = base; *p != '\0' && length < sizeof(clean) - 1; ++p) {
        unsigned char c = (unsigned char)*p;
        clean[length++] = (c >= 32 && c < 127) ? (char)c : '?';
    }
    clean[length] = '\0';
    Diag_Logf("scenario: %s", clean);
}

void Diag_Log_Crash(unsigned long long offset, char const* module_name)
{
    if (!Diag_Enabled()) {
        return;
    }
    if (module_name != NULL && module_name[0] != '\0') {
        Diag_Logf("crash: address 0x%08llx of %s", offset, module_name);
    } else {
        Diag_Logf("crash: address 0x%08llx", offset);
    }
}
