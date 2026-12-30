/*
 * sim_win.c -- the simulator's Windows build: see sim_win.h. (Empty elsewhere.)
 */
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>

#include "sim_win.h"

static int at(int fd, void *buf, unsigned n, uint64_t off, int wr)
{
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    OVERLAPPED o;
    DWORD done = 0;

    memset(&o, 0, sizeof o);
    o.Offset = (DWORD)off;
    o.OffsetHigh = (DWORD)(off >> 32);
    if (wr ? !WriteFile(h, buf, n, &done, &o) : !ReadFile(h, buf, n, &done, &o))
        return -1;
    return (int)done;
}

int win_pread(int fd, void *buf, unsigned n, uint64_t off) { return at(fd, buf, n, off, 0); }
int win_pwrite(int fd, const void *buf, unsigned n, uint64_t off) { return at(fd, (void *)buf, n, off, 1); }

FILE *win_run(char *cmdline, void **proc)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE rd, wr, nul;
    BOOL ok;
    int fd;

    if (!CreatePipe(&rd, &wr, &sa, 0))
        return NULL;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = wr;
    si.hStdError = nul;
    ok = CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        return NULL;
    }
    CloseHandle(pi.hThread);
    *proc = pi.hProcess;
    fd = _open_osfhandle((intptr_t)rd, _O_RDONLY | _O_BINARY);
    return _fdopen(fd, "rb");
}

void win_stop(void *proc)
{
    TerminateProcess(proc, 0);               /* (nothing when it has ended) */
    WaitForSingleObject(proc, 2000);
    CloseHandle(proc);
}

int win_wait(void *proc)
{
    DWORD code = 1;
    int r = WaitForSingleObject(proc, 10000) == WAIT_OBJECT_0 && GetExitCodeProcess(proc, &code) ? (int)code : -1;

    CloseHandle(proc);
    return r;
}

int win_temp(char *path, unsigned cap)
{
    char dir[MAX_PATH + 1], f[MAX_PATH + 1];

    if (!GetTempPathA(sizeof dir, dir) || !GetTempFileNameA(dir, "eco", 0, f) || strlen(f) >= cap)
        return -1;
    strcpy(path, f);
    return 0;
}

struct tm *win_localtime(const time_t *t, struct tm *out) { return localtime_s(out, t) ? NULL : out; }
#else
typedef int sim_win_empty;                   /* (a C file must hold something) */
#endif
