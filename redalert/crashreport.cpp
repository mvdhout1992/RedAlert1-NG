#include "crashreport.h"
#include "diaglog.h"

#if defined(_WIN32) && !defined(REMASTER_BUILD)

#include "function.h"
#include "settings.h"
#include "common/paths.h"
#include "common/utf.h"
#include <windows.h>
#include <dbghelp.h>
#include <tchar.h>

typedef BOOL(WINAPI* MiniDumpWriteDumpType)(HANDLE,
                                            DWORD,
                                            HANDLE,
                                            MINIDUMP_TYPE,
                                            PMINIDUMP_EXCEPTION_INFORMATION,
                                            PMINIDUMP_USER_STREAM_INFORMATION,
                                            PMINIDUMP_CALLBACK_INFORMATION);

static char const MEMORY_DUMP_NAME[] = "ra95crash_memory.dmp";

/*
** These are set up in advance, because the heap may be damaged after a crash.
*/
static MiniDumpWriteDumpType WriteDump = NULL;
static TCHAR DumpFolder[MAX_PATH];

struct CrashType
{
    EXCEPTION_POINTERS* Exception;
    DWORD ThreadId;
};

static bool Save_Dump(char const* name, MINIDUMP_TYPE type, CrashType const* crash)
{
    if (WriteDump == NULL) {
        return false;
    }

    /*
    ** The names only have ASCII characters.
    */
    TCHAR path[MAX_PATH + 64];
    int length = lstrlen(DumpFolder);
    memcpy(path, DumpFolder, length * sizeof(TCHAR));
    path[length++] = '\\';
    for (int i = 0; name[i] != '\0'; i++) {
        path[length++] = name[i];
    }
    path[length] = '\0';

    HANDLE file = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    MINIDUMP_EXCEPTION_INFORMATION info;
    info.ThreadId = crash->ThreadId;
    info.ExceptionPointers = crash->Exception;
    info.ClientPointers = FALSE;
    BOOL const ok = WriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, &info, NULL, NULL);
    CloseHandle(file);
    return ok != FALSE;
}

static DWORD WINAPI Report_Crash(void* data)
{
    CrashType const* crash = (CrashType const*)data;
    char* address = (char*)crash->Exception->ExceptionRecord->ExceptionAddress;

    /*
    ** Windows loads the game at another address each time, so the position inside of the module is what identifies the
    ** crash.
    */
    char module[MAX_PATH] = "";
    char* base = NULL;
    MEMORY_BASIC_INFORMATION memory;
    if (VirtualQuery(address, &memory, sizeof(memory)) != 0 && memory.AllocationBase != NULL
        && GetModuleFileNameA((HMODULE)memory.AllocationBase, module, sizeof(module)) != 0) {
        module[sizeof(module) - 1] = '\0';
        base = (char*)memory.AllocationBase;
    }
    char const* slash = strrchr(module, '\\');
    char const* module_name = slash != NULL ? slash + 1 : module;
    unsigned long long const offset = address - base;
    Diag_Log_Crash(offset, base != NULL ? module_name : NULL);

    char dump_name[64];
    snprintf(dump_name, sizeof(dump_name), "ra95crash-0x%08llx.dmp", offset);
    bool const has_dump = Save_Dump(dump_name, MiniDumpNormal, crash);
    bool const has_memory =
        Settings.Options.GenerateMemoryDump && Save_Dump(MEMORY_DUMP_NAME, MiniDumpWithFullMemory, crash);

    /*
    ** Nobody would see or close the message in a game that was started minimized.
    */
    if (Settings.Startup.Minimized) {
        return 0;
    }

    char text[1024];
    int length = snprintf(text,
                          sizeof(text),
                          "Red Alert crashed at address 0x%08llx%s%s.",
                          offset,
                          base != NULL ? " of " : "",
                          base != NULL ? module_name : "");
    if (has_dump) {
        length += snprintf(text + length,
                           sizeof(text) - length,
                           "\n\nA crash dump file with the name '%s' has been saved in the user folder of the game. "
                           "It helps the developers to find the cause.",
                           dump_name);
    }
    if (has_memory) {
        snprintf(text + length,
                 sizeof(text) - length,
                 "\n\nIn addition a memory dump with the name '%s' has been created.",
                 MEMORY_DUMP_NAME);
    }

    ClipCursor(NULL);
    MessageBoxA(
        NULL, text, "Command & Conquer: Red Alert just crashed!", MB_ICONERROR | MB_OK | MB_SETFOREGROUND | MB_TOPMOST);
    return 0;
}

static LONG WINAPI Crash_Handler(EXCEPTION_POINTERS* exception)
{
    /*
    ** Another crash while this one is reported must not start over.
    */
    static LONG _is_reported = 0;
    if (InterlockedExchange(&_is_reported, 1) != 0) {
        return EXCEPTION_EXECUTE_HANDLER;
    }

    /*
    ** Another thread does the work, since the stack of this one may have run out.
    */
    static CrashType _crash;
    _crash.Exception = exception;
    _crash.ThreadId = GetCurrentThreadId();

    HANDLE thread = CreateThread(NULL, 0, Report_Crash, &_crash, 0, NULL);
    if (thread != NULL) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }

    /*
    ** Ends the game, with the code of the exception as the exit code.
    */
    return EXCEPTION_EXECUTE_HANDLER;
}

void Install_Crash_Handler(void)
{
    HMODULE library = LoadLibraryA("dbghelp.dll");
    if (library != NULL) {
        WriteDump = (MiniDumpWriteDumpType)(void*)GetProcAddress(library, "MiniDumpWriteDump");
    }
    lstrcpyn(DumpFolder, UTF8ToTCHAR(Paths.User_Path()), MAX_PATH);
    SetUnhandledExceptionFilter(Crash_Handler);
}

#endif
