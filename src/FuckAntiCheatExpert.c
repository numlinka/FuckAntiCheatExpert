// Licensed under the GNU General Public License v3.0, see <http://www.gnu.org/licenses/gpl-3.0.html>.
// FuckAntiCheatExpert Copyright (c) 2025 numlinka

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <tlhelp32.h>
#include <winternl.h>

#define SystemMemoryListInformation 80

typedef enum _SYSTEM_MEMORY_LIST_COMMAND {
    MemoryCaptureAccessedBits,
    MemoryCaptureAndResetAccessedBits,
    MemoryEmptyWorkingSets,
    MemoryFlushModifiedList,
    MemoryPurgeStandbyList,
    MemoryPurgeLowPriorityStandbyList,
    MemoryCommandMax
} SYSTEM_MEMORY_LIST_COMMAND;

typedef NTSTATUS(WINAPI *NtSetSystemInformationFunc) (
    int SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength
);

HMODULE hNtDll = NULL;
NtSetSystemInformationFunc NtSetSystemInformation = NULL;

BOOL EnablePrivilege(LPCTSTR privilege) {
    HANDLE hToken;
    TOKEN_PRIVILEGES tp;
    LUID luid;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken))
        return FALSE;

    if (!LookupPrivilegeValue(NULL, privilege, &luid))
        return FALSE;

    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL))
        return FALSE;

    CloseHandle(hToken);
    return TRUE;
}

BOOL EnableDebugPrivilege() {
    HANDLE hToken;
    TOKEN_PRIVILEGES tp;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
        return FALSE;
    }

    if (!LookupPrivilegeValue(NULL, SE_DEBUG_NAME, &tp.Privileges[0].Luid)) {
        CloseHandle(hToken);
        return FALSE;
    }

    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    BOOL result = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL);
    CloseHandle(hToken);

    return result && (GetLastError() != ERROR_NOT_ALL_ASSIGNED);
}

BOOL RunAsAdmin() {
    char szPath[MAX_PATH];
    if (GetModuleFileName(NULL, szPath, ARRAYSIZE(szPath)) == 0)
        return FALSE;

    SHELLEXECUTEINFO sei = {
        sizeof(SHELLEXECUTEINFO),
        0,
        NULL,
        "runas",
        szPath,
        NULL,
        NULL,
        SW_SHOWNORMAL,
        0,
        NULL,
        NULL,
        NULL,
        NULL
    };

    return ShellExecuteEx(&sei);
}

int cpu_core_count() {
    SYSTEM_INFO sysinfo;
    GetSystemInfo(&sysinfo);
    return sysinfo.dwNumberOfProcessors;
}

int* find_processes_by_name(const char* name) {
    PROCESSENTRY32 pe32;
    HANDLE hSnapshot = NULL;
    int count = 0;
    int* result = NULL;
    int* temp = NULL;
    int i = 1;

    pe32.dwSize = sizeof(PROCESSENTRY32);

    hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        return NULL;
    }

    result = (int*)malloc(2 * sizeof(int));
    if (result == NULL) {
        CloseHandle(hSnapshot);
        return NULL;
    }
    result[0] = 0;

    if (Process32First(hSnapshot, &pe32)) {
        do {
            if (_stricmp(pe32.szExeFile, name) == 0) {
                temp = (int*)realloc(result, (i + 1) * sizeof(int));
                if (temp == NULL) {
                    free(result);
                    CloseHandle(hSnapshot);
                    return NULL;
                }
                result = temp;
                
                result[i] = pe32.th32ProcessID;
                i++;
                result[0] = i - 1;
            }
        } while (Process32Next(hSnapshot, &pe32));
    }

    CloseHandle(hSnapshot);

    if (result[0] == 0) {
        free(result);
        return NULL;
    }

    return result;
}

int set_process_priority(int pid, DWORD priority) {
    HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION, FALSE, (DWORD)pid);
    if (hProcess == NULL) {
        return GetLastError() + 0x10000000;
    }

    if (!SetPriorityClass(hProcess, priority)) {
        return GetLastError() + 0x20000000;
    }

    CloseHandle(hProcess);
    return 0;
}

int set_process_affinity(int pid, DWORD_PTR affinity_mask) {
    HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION, FALSE, (DWORD)pid);
    if (hProcess == NULL) {
        return GetLastError() + 0x10000000;
    }

    if (!SetProcessAffinityMask(hProcess, affinity_mask)) {
        return GetLastError() + 0x20000000;
        CloseHandle(hProcess);
    }

    CloseHandle(hProcess);
    return 0;
}

void fuck_ace(char* name) { 
    int e_code = 0;
    int* pids = find_processes_by_name(name);
    if (pids == NULL) {
        return;
    }
    int core_count = cpu_core_count();
    DWORD_PTR affinity_mask = 1 << (core_count - 1);

    printf("Setting %s process priority... ", name);
    for (int i = 1; i <= pids[0]; i++) {
        e_code = set_process_priority(pids[i], IDLE_PRIORITY_CLASS);
    }

    if (e_code == 0) printf("Done\n");
    else printf("Failed ( 0x%X )\n", e_code);
    e_code = 0;

    printf("Setting %s process affinity [%d]... ", name, core_count);
    for (int i = 1; i <= pids[0]; i++) {
        e_code = set_process_affinity(pids[i], affinity_mask);
    }

    if (e_code == 0) printf("Done\n");
    else printf("Failed ( 0x%X )\n", e_code);

    free(pids);
}

void empty_working_sets() {
    printf("Emptying working sets... ");
    SYSTEM_MEMORY_LIST_COMMAND cmd = MemoryEmptyWorkingSets;
    NTSTATUS status = NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
    if (status == 0) printf("Done\n");
    else printf("Failed ( 0x%X )\n", status);
}

void empty_modified_page_list() {
    printf("Emptying modified page list... ");
    SYSTEM_MEMORY_LIST_COMMAND cmd = MemoryFlushModifiedList;
    NTSTATUS status = NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
    if (status == 0) printf("Done\n");
    else printf("Failed ( 0x%X )\n", status);
}

void empty_standby_list() {
    printf("Emptying standby list... ");
    SYSTEM_MEMORY_LIST_COMMAND cmd = MemoryPurgeStandbyList;
    NTSTATUS status = NtSetSystemInformation(SystemMemoryListInformation, &cmd, sizeof(cmd));
    if (status == 0) printf("Done\n");
    else printf("Failed ( 0x%X )\n", status);
}

BOOL initial_ntdll() {
    unsigned int status = 0;

    printf("Enabling SeProfileSingleProcessPrivilege... ");
    status = EnablePrivilege(SE_PROF_SINGLE_PROCESS_NAME);
    if (status == TRUE) printf("Done\n");
    else printf("Failed\n");

    printf("Loading ntdll.dll... ");
    hNtDll = LoadLibraryA("ntdll.dll");
    if (!hNtDll) {
        printf("Failed\n");
        return FALSE;
    } else {
        printf("Done\n");
    }

    printf("Loading NtQuerySystemInformation... ");
    NtSetSystemInformation = (NtSetSystemInformationFunc)GetProcAddress(hNtDll, "NtSetSystemInformation");
    if (!NtSetSystemInformation) {
        printf("Failed\n");
        FreeLibrary(hNtDll);
        hNtDll = NULL;
        return FALSE;
    }

    printf("Done\n");
    return TRUE;
}

void release() {
    printf("Releasing... ");
    if (hNtDll) {
        FreeLibrary(hNtDll);
        hNtDll = NULL;
        NtSetSystemInformation = NULL;
    }
    printf("Done\n");
}

int main() {
    printf("FuckAntiCheatExpert v1.0 -by numlinka\n\n");

    BOOL isAdmin = FALSE;
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    PSID AdministratorsGroup = NULL;
    if (AllocateAndInitializeSid(&NtAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &AdministratorsGroup)) {
        CheckTokenMembership(NULL, AdministratorsGroup, &isAdmin);
        FreeSid(AdministratorsGroup);
    }

    if (!isAdmin) {
        if (!RunAsAdmin()) {
            printf("Failed to run as administrator.\n\n");
            return 1;
        }
        return 0;
    }

    EnableDebugPrivilege();
    char *SGuard64 = "SGuard64.exe";
    char *SGuardSvc64 = "SGuardSvc64.exe";
    fuck_ace(SGuard64);
    fuck_ace(SGuardSvc64);

    if (!initial_ntdll()) {
        printf("Initialization ntdll failed.\n\n");
        return 1;
    }

    empty_working_sets();
    empty_modified_page_list();
    empty_standby_list();
    release();

    printf("\n");
    return 0;
}
