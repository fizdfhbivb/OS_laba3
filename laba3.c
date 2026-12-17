#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>

static int *number;
static HANDLE ready;
static HANDLE sent;

static void winError(const char *operation)
{
    fprintf(stderr, "%s: Windows error %lu\n", operation, GetLastError());
    exit(1);
}

static int isPrime(int n)
{
    if (n < 2)
        return 0;

    for (long long d = 2; d * d <= n; d++) {
        if (n % d == 0)
            return 0;
    }
    return 1;
}

static int child(void)
{
    FILE *file = fopen("result.txt", "w");
    if (file == NULL) {
        perror("result.txt");
        return 1;
    }

    while (1) {
        if (!SetEvent(ready))
            winError("SetEvent");
        if (WaitForSingleObject(sent, INFINITE) == WAIT_FAILED)
            winError("WaitForSingleObject");

        int n = *number;
        if (n < 0 || isPrime(n))
            break;

        if (n == 0 || n == 1)
            continue;

        if (fprintf(file, "%d\n", n) < 0 || fflush(file) != 0) {
            perror("result.txt");
            fclose(file);
            return 1;
        }
    }

    if (fclose(file) != 0) {
        perror("result.txt");
        return 1;
    }
    return 0;
}

static int readNumber(void)
{
    char line[128];
    while (1) {
        printf("n = ");
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) {
            if (ferror(stdin))
                perror("stdin");
            return -1;
        }

        if (strchr(line, '\n') == NULL && !feof(stdin)) {
            int c;
            do {
                c = getchar();
            } while (c != '\n' && c != EOF);
            puts("Line too long.");
            continue;
        }

        char *end;
        errno = 0;
        long n = strtol(line, &end, 10);
        if (end != line && errno == 0) {
            while (*end == ' ' || *end == '\t')
                end++;
            if (*end == '\n' || *end == '\0')
                return (int)n;
        }
        puts("Enter one integer per line.");
    }
}

static HANDLE startChild(void)
{
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (length == 0 || length == MAX_PATH)
        winError("GetModuleFileName");

    wchar_t command[] = L"lab3.exe child";
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        winError("CreateProcess");
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static int parent(void)
{
    HANDLE process = startChild();
    HANDLE objects[] = {process, ready};
    while (1) {
        DWORD result = WaitForMultipleObjects(2, objects, FALSE, INFINITE);
        if (result == WAIT_FAILED)
            winError("WaitForMultipleObjects");
        if (result == WAIT_OBJECT_0)
            break;

        *number = readNumber();
        if (!SetEvent(sent))
            winError("SetEvent");
    }

    DWORD code;
    if (!GetExitCodeProcess(process, &code))
        winError("GetExitCodeProcess");
    CloseHandle(process);
    if (ferror(stdin))
        return 1;
    return (int)code;
}

int main(int argc, char *argv[])
{
    int isChild = argc == 2 && strcmp(argv[1], "child") == 0;

    const char *name = "Local\\Lab3_Number";
    HANDLE map;
    if (isChild) {
        map = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name);
        if (map == NULL)
            winError("OpenFileMapping");
    } else {
        map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                                 0, sizeof(int), name);
        if (map == NULL || GetLastError() == ERROR_ALREADY_EXISTS)
            winError("CreateFileMapping");
    }

    number = MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(int));
    if (number == NULL)
        winError("MapViewOfFile");

    ready = CreateEventA(NULL, FALSE, FALSE, "Local\\Lab3_Ready");
    if (ready == NULL)
        winError("CreateEvent");
    sent = CreateEventA(NULL, FALSE, FALSE, "Local\\Lab3_Sent");
    if (sent == NULL)
        winError("CreateEvent");

    int result;
    if (isChild)
        result = child();
    else
        result = parent();

    UnmapViewOfFile(number);
    CloseHandle(map);
    CloseHandle(ready);
    CloseHandle(sent);
    return result;
}
