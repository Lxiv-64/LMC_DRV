#include "shim.h"
#include <setupapi.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#if LMC_WITH_FIRMWARE
#include "firmware_blob.h"
#endif

void shim_log(const char *fmt, ...)
{
    static int checked = 0;
    static FILE *f = NULL;
    char path[MAX_PATH];
    va_list ap;
    if (!checked) {
        checked = 1;
        if (GetEnvironmentVariableA("LMC_SHIM_LOG", path, MAX_PATH) > 0) {
            f = fopen(path, "a");
        }
    }
    if (!f) return;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fflush(f);
}

typedef struct { UCHAR bLength, bDescriptorType, bEndpointAddress, bmAttributes; USHORT wMaxPacketSize; UCHAR bInterval; } MY_EP_DESC;
typedef struct { UCHAR RequestType, Request; USHORT Value, Index, Length; } MY_SETUP;

typedef BOOL (WINAPI *P_WinUsb_Initialize)(HANDLE, void **);
typedef BOOL (WINAPI *P_WinUsb_Free)(void *);
typedef BOOL (WINAPI *P_WinUsb_WritePipe)(void *, UCHAR, PUCHAR, ULONG, PULONG, LPOVERLAPPED);
typedef BOOL (WINAPI *P_WinUsb_ReadPipe)(void *, UCHAR, PUCHAR, ULONG, PULONG, LPOVERLAPPED);
typedef BOOL (WINAPI *P_WinUsb_ResetPipe)(void *, UCHAR);
typedef BOOL (WINAPI *P_WinUsb_AbortPipe)(void *, UCHAR);
typedef BOOL (WINAPI *P_WinUsb_FlushPipe)(void *, UCHAR);
typedef BOOL (WINAPI *P_WinUsb_SetPipePolicy)(void *, UCHAR, ULONG, ULONG, PVOID);
typedef BOOL (WINAPI *P_WinUsb_ControlTransfer)(void *, MY_SETUP, PUCHAR, ULONG, PULONG, LPOVERLAPPED);

static P_WinUsb_Initialize       pInitialize;
static P_WinUsb_Free             pFree;
static P_WinUsb_WritePipe        pWritePipe;
static P_WinUsb_ReadPipe         pReadPipe;
static P_WinUsb_ResetPipe        pResetPipe;
static P_WinUsb_AbortPipe        pAbortPipe;
static P_WinUsb_FlushPipe        pFlushPipe;
static P_WinUsb_SetPipePolicy    pSetPipePolicy;
static P_WinUsb_ControlTransfer  pControlTransfer;

static int winusb_loaded = 0;
static int dbg_last_error = 0;

/* recursive CRITICAL_SECTION, lazily initialized (thread-safety like original Mio_MutexDevio) */
static CRITICAL_SECTION g_cs;
static volatile LONG g_cs_state = 0;

void __cdecl shim_lock(void)
{
    if (g_cs_state != 2) {
        if (InterlockedCompareExchange(&g_cs_state, 1, 0) == 0) {
            InitializeCriticalSection(&g_cs);
            InterlockedExchange(&g_cs_state, 2);
        } else {
            while (g_cs_state != 2) Sleep(0);
        }
    }
    EnterCriticalSection(&g_cs);
}

void __cdecl shim_unlock(void)
{
    LeaveCriticalSection(&g_cs);
}

/* Interface GUID published by WinUSB per LightBurn ezcad2.inf (DeviceInterfaceGUIDs) */
static const GUID kWinUsbIfGuid = { 0x76650bf0, 0x545c, 0x4b30,
    { 0xb6, 0x52, 0xf6, 0x29, 0x91, 0xfc, 0x89, 0xe9 } };

#define MAX_BOARDS 8
#define PIPE_CMD_OUT   0x02
#define PIPE_RESULT_IN 0x88
#define PIPE_EP81_IN   0x81
#define PIPE_EP01_OUT  0x01
#define PIPE_TIMEOUT_MS 1000

board_t g_boards[MAX_BOARDS];
int g_sim = 0;
uint16_t g_last_blk[6];

static int winusb_init(void)
{
    HMODULE h;
    if (winusb_loaded) return 1;
    h = LoadLibraryA("winusb.dll");
    if (!h) { dbg_last_error = (int)GetLastError(); return 0; }
    pInitialize      = (P_WinUsb_Initialize)      GetProcAddress(h, "WinUsb_Initialize");
    pFree            = (P_WinUsb_Free)            GetProcAddress(h, "WinUsb_Free");
    pWritePipe       = (P_WinUsb_WritePipe)       GetProcAddress(h, "WinUsb_WritePipe");
    pReadPipe        = (P_WinUsb_ReadPipe)        GetProcAddress(h, "WinUsb_ReadPipe");
    pResetPipe       = (P_WinUsb_ResetPipe)       GetProcAddress(h, "WinUsb_ResetPipe");
    pAbortPipe       = (P_WinUsb_AbortPipe)       GetProcAddress(h, "WinUsb_AbortPipe");
    pFlushPipe       = (P_WinUsb_FlushPipe)       GetProcAddress(h, "WinUsb_FlushPipe");
    pSetPipePolicy   = (P_WinUsb_SetPipePolicy)   GetProcAddress(h, "WinUsb_SetPipePolicy");
    pControlTransfer = (P_WinUsb_ControlTransfer) GetProcAddress(h, "WinUsb_ControlTransfer");
    if (!pInitialize || !pFree || !pWritePipe || !pReadPipe) { dbg_last_error = -1000; return 0; }
    winusb_loaded = 1;
    return 1;
}

void __cdecl shim_get_class_guid(GUID *g) { if (g) *g = kWinUsbIfGuid; }
int __cdecl shim_dbg_last_error(void) { return dbg_last_error; }

int __cdecl shim_dbg_count(void)
{
    int i, n = 0;
    for (i = 0; i < MAX_BOARDS; i++) if (g_boards[i].used) n++;
    return n;
}

/* case-insensitive substring for ASCII text inside a wide DevicePath */
static int wpath_contains(const wchar_t *path, const wchar_t *needle)
{
    size_t nl = wcslen(needle);
    const wchar_t *p;
    if (!path || !needle) return 0;
    for (p = path; *p; p++) {
        size_t i;
        for (i = 0; i < nl; i++) {
            wchar_t a = p[i], b = needle[i];
            if (a >= L'A' && a <= L'Z') a += 32;
            if (b >= L'A' && b <= L'Z') b += 32;
            if (a != b) break;
        }
        if (i == nl) return 1;
    }
    return 0;
}

static HANDLE open_by_index(unsigned idx, wchar_t *pathOut, DWORD pathCch)
{
    HDEVINFO hdi;
    SP_DEVICE_INTERFACE_DATA did;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail = NULL;
    DWORD req = 0, need = 0;
    HANDLE dev = INVALID_HANDLE_VALUE;

    if (pathOut && pathCch) pathOut[0] = 0;
    if (!winusb_init()) return INVALID_HANDLE_VALUE;
    hdi = SetupDiGetClassDevsW(&kWinUsbIfGuid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hdi == INVALID_HANDLE_VALUE) { dbg_last_error = 2000 + (int)GetLastError(); return INVALID_HANDLE_VALUE; }
    dbg_last_error = 1001;
    ZeroMemory(&did, sizeof(did));
    did.cbSize = sizeof(did);
    if (!SetupDiEnumDeviceInterfaces(hdi, NULL, &kWinUsbIfGuid, idx, &did)) {
        dbg_last_error = 3000 + (int)GetLastError();
        SetupDiDestroyDeviceInfoList(hdi);
        return INVALID_HANDLE_VALUE;
    }
    dbg_last_error = 1002;
    SetupDiGetDeviceInterfaceDetailW(hdi, &did, NULL, 0, &need, NULL);
    if (need == 0) { dbg_last_error = 4000 + (int)GetLastError(); SetupDiDestroyDeviceInfoList(hdi); return INVALID_HANDLE_VALUE; }
    detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need);
    if (!detail) { dbg_last_error = 1003; SetupDiDestroyDeviceInfoList(hdi); return INVALID_HANDLE_VALUE; }
    detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
    if (!SetupDiGetDeviceInterfaceDetailW(hdi, &did, detail, need, &req, NULL)) {
        dbg_last_error = 5000 + (int)GetLastError();
        HeapFree(GetProcessHeap(), 0, detail);
        SetupDiDestroyDeviceInfoList(hdi);
        return INVALID_HANDLE_VALUE;
    }
    dbg_last_error = 1005;
    if (pathOut && pathCch) {
        wcsncpy(pathOut, detail->DevicePath, pathCch - 1);
        pathOut[pathCch - 1] = 0;
    }
    dev = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
    if (dev == INVALID_HANDLE_VALUE) dbg_last_error = 6000 + (int)GetLastError();
    else dbg_last_error = 1006;
    HeapFree(GetProcessHeap(), 0, detail);
    SetupDiDestroyDeviceInfoList(hdi);
    return dev;
}

/* find the first WinUSB interface whose path contains the given pid token, returns its index or -1 */
static int find_interface_by_pid(const wchar_t *pidToken)
{
    HDEVINFO hdi;
    int idx, found = -1;
    if (!winusb_init()) return -1;
    hdi = SetupDiGetClassDevsW(&kWinUsbIfGuid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hdi == INVALID_HANDLE_VALUE) return -1;
    for (idx = 0; idx < MAX_BOARDS; idx++) {
        SP_DEVICE_INTERFACE_DATA did;
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
        DWORD need = 0, req = 0;
        ZeroMemory(&did, sizeof(did));
        did.cbSize = sizeof(did);
        if (!SetupDiEnumDeviceInterfaces(hdi, NULL, &kWinUsbIfGuid, (DWORD)idx, &did)) break;
        SetupDiGetDeviceInterfaceDetailW(hdi, &did, NULL, 0, &need, NULL);
        if (!need) continue;
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need);
        if (!detail) continue;
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (SetupDiGetDeviceInterfaceDetailW(hdi, &did, detail, need, &req, NULL)) {
            if (wpath_contains(detail->DevicePath, pidToken)) { found = idx; }
        }
        HeapFree(GetProcessHeap(), 0, detail);
        if (found >= 0) break;
    }
    SetupDiDestroyDeviceInfoList(hdi);
    return found;
}

/* Loader firmware upload (ported from vendor Lmcv2u.sys FUN_000173d0):
   vendor control transfers (bmRequestType 0x40, bRequest 0xA0):
   INIT (wValue 0xE600, 1 byte 0x01) -> chunks from firmware_blob.h -> FINAL (wValue 0xE600, 1 byte 0x00). */
static int fw_upload(void *wu)
{
#if !LMC_WITH_FIRMWARE
    (void)wu;
    shim_log("fw: build compiled without vendor firmware blob (loader upload disabled)\n");
    return 0;
#else
    MY_SETUP sp;
    DWORD n = 0;
    unsigned char b1 = 0x01, b0 = 0x00;
    unsigned char tmp[64];
    size_t i, total = 0;
    if (!wu || !pControlTransfer) { shim_log("fw: no control transfer api\n"); return 0; }
    sp.RequestType = 0x40; sp.Request = 0xA0; sp.Index = 0;
    sp.Value = 0xE600; sp.Length = 1;
    if (!pControlTransfer(wu, sp, &b1, 1, &n, NULL)) {
        shim_log("fw: INIT failed err=%d\n", (int)GetLastError());
        return 0;
    }
    for (i = 0; i < FW_CHUNK_COUNT; i++) {
        if (fw_chunks[i].len > sizeof(tmp)) { shim_log("fw: bad chunk len\n"); return 0; }
        memcpy(tmp, fw_chunks[i].data, fw_chunks[i].len);   /* WinUSB needs writable buffer */
        sp.Value = fw_chunks[i].wValue;
        sp.Length = fw_chunks[i].len;
        if (!pControlTransfer(wu, sp, tmp, fw_chunks[i].len, &n, NULL)) {
            shim_log("fw: chunk %u/%u failed (wValue=%04x len=%u) err=%d\n", (unsigned)i,
                     (unsigned)FW_CHUNK_COUNT, fw_chunks[i].wValue, fw_chunks[i].len, (int)GetLastError());
            return 0;
        }
        total += fw_chunks[i].len;
    }
    sp.Value = 0xE600; sp.Length = 1;
    if (!pControlTransfer(wu, sp, &b0, 1, &n, NULL)) {
        shim_log("fw: FINAL failed err=%d\n", (int)GetLastError());
        return 0;
    }
    shim_log("fw: uploaded %u chunks, %u bytes\n", (unsigned)FW_CHUNK_COUNT, (unsigned)total);
    return 1;
#endif
}

static int board_init_pipes(board_t *b, HANDLE dev)
{
    void *wu = NULL;
    UINT32 to = PIPE_TIMEOUT_MS;
    UINT32 to_short = 120;
    DWORD n = 0;
    unsigned char junk[64];
    int i, cleaned = 0;
    if (!pInitialize(dev, &wu) || !wu) { dbg_last_error = 7000 + (int)GetLastError(); return 0; }
    b->dev = dev;
    b->winusb = wu;
    b->used = 1;
    /* clear halted/stalled pipe state possibly left by a previous session */
    if (pResetPipe) {
        pResetPipe(wu, PIPE_CMD_OUT);
        pResetPipe(wu, PIPE_EP01_OUT);
        pResetPipe(wu, PIPE_RESULT_IN);
        pResetPipe(wu, PIPE_EP81_IN);
    }
    if (pSetPipePolicy) {
        pSetPipePolicy(wu, PIPE_RESULT_IN, 3, sizeof(to), &to);
        pSetPipePolicy(wu, PIPE_EP81_IN, 3, sizeof(to), &to);
        pSetPipePolicy(wu, PIPE_CMD_OUT, 3, sizeof(to), &to);
        pSetPipePolicy(wu, PIPE_EP01_OUT, 3, sizeof(to), &to);
        /* drain stale replies that may be left on IN endpoints by a previous session/process */
        if (pReadPipe && pSetPipePolicy) {
            pSetPipePolicy(wu, PIPE_EP81_IN, 3, sizeof(to_short), &to_short);
            pSetPipePolicy(wu, PIPE_RESULT_IN, 3, sizeof(to_short), &to_short);
            for (i = 0; i < 8; i++) {
                if (!pReadPipe(wu, PIPE_EP81_IN, junk, sizeof(junk), &n, NULL)) break;
                cleaned++;
            }
            for (i = 0; i < 8; i++) {
                if (!pReadPipe(wu, PIPE_RESULT_IN, junk, 8, &n, NULL)) break;
                cleaned++;
            }
            pSetPipePolicy(wu, PIPE_EP81_IN, 3, sizeof(to), &to);
            pSetPipePolicy(wu, PIPE_RESULT_IN, 3, sizeof(to), &to);
        }
    }
    if (cleaned) shim_log("drained %d stale packets on open\n", cleaned);
    return 1;
}

static int open_slot(int slot)
{
    HANDLE dev;
    wchar_t path[512];
    int i;
    if (slot < 0 || slot >= MAX_BOARDS) return 0;
    dev = open_by_index((unsigned)slot, path, 512);
    if (dev == INVALID_HANDLE_VALUE) { shim_log("open_slot(%d) FAIL err=%d\n", slot, dbg_last_error); return 0; }
    if (wpath_contains(path, L"pid_9980")) {
        void *wu = NULL;
        int ok;
        shim_log("open_slot(%d): loader PID 9980 detected, uploading firmware\n", slot);
        if (!pInitialize(dev, &wu) || !wu) {
            shim_log("loader: WinUsb_Initialize failed err=%d\n", (int)GetLastError());
            CloseHandle(dev);
            return 0;
        }
        ok = fw_upload(wu);
        if (pFree) pFree(wu);
        CloseHandle(dev);
        if (!ok) { shim_log("firmware upload FAILED\n"); return 0; }
        for (i = 0; i < 200; i++) {
            int idx = find_interface_by_pid(L"pid_9899");
            if (idx >= 0) {
                wchar_t p2[512];
                HANDLE d2 = open_by_index((unsigned)idx, p2, 512);
                if (d2 != INVALID_HANDLE_VALUE) {
                    if (wpath_contains(p2, L"pid_9899") && !wpath_contains(p2, L"pid_9980")) {
                        if (board_init_pipes(&g_boards[slot], d2)) {
                            shim_log("open_slot(%d): firmware loaded, device now PID 9899 (idx=%d)\n", slot, idx);
                            return 1;
                        }
                    }
                    CloseHandle(d2);
                }
            }
            Sleep(100);
        }
        shim_log("open_slot(%d): timeout waiting for PID 9899 after firmware upload\n", slot);
        return 0;
    }
    if (!board_init_pipes(&g_boards[slot], dev)) { shim_log("init_pipes(%d) FAIL err=%d\n", slot, dbg_last_error); CloseHandle(dev); return 0; }
    shim_log("open_slot(%d) OK\n", slot);
    return 1;
}

int __cdecl shim_MIO_Open_impl(int flag)
{
    int i, res = 0;
    shim_lock();
    g_sim = flag ? 1 : 0;
    if (flag) { shim_unlock(); return 1; }
    for (i = 0; i < MAX_BOARDS; i++) { if (open_slot(i)) res = 1; else break; }
    shim_unlock();
    return res;
}

int __cdecl shim_MIO_OpenNewDev_impl(void)
{
    int i;
    shim_lock();
    if (g_sim) { shim_unlock(); return -1; }
    for (i = 0; i < MAX_BOARDS; i++) if (!g_boards[i].used && open_slot(i)) { shim_unlock(); return i; }
    shim_unlock();
    return -1;
}

void __cdecl shim_MIO_Close_impl(int board)
{
    if (board < 0 || board >= MAX_BOARDS) return;
    shim_lock();
    if (!g_boards[board].used) { shim_unlock(); return; }
    if (g_boards[board].winusb && pFree) pFree(g_boards[board].winusb);
    if (g_boards[board].dev != INVALID_HANDLE_VALUE) CloseHandle(g_boards[board].dev);
    ZeroMemory(&g_boards[board], sizeof(board_t));
    shim_unlock();
}

void __cdecl shim_MIO_CloseAll_impl(void)
{
    int i;
    for (i = 0; i < MAX_BOARDS; i++) shim_MIO_Close_impl(i);
}

void * __cdecl shim_MIO_GetDevHandle_impl(int board)
{
    if (board < 0 || board >= MAX_BOARDS || !g_boards[board].used)
        return (void *)(intptr_t)-1;
    return g_boards[board].dev;
}

void __cdecl shim_info_map(uint16_t out[8])
{
    int i;
    if (!out) return;
    for (i = 0; i < 8; i++) out[i] = (g_sim ? (i == 0) : (g_boards[i].used ? 1 : 0));
}

int __cdecl shim_xfer_write(int board, unsigned char ep, const void *buf, unsigned long len)
{
    DWORD n = 0;
    if (board < 0 || board >= MAX_BOARDS || !g_boards[board].used) return -1;
    if (!pWritePipe(g_boards[board].winusb, ep, (PUCHAR)buf, len, &n, NULL)) {
        dbg_last_error = (int)GetLastError(); return -2;
    }
    return (int)n;
}

int __cdecl shim_xfer_read(int board, unsigned char ep, void *buf, unsigned long len, int *got)
{
    DWORD n = 0;
    if (board < 0 || board >= MAX_BOARDS || !g_boards[board].used) return -1;
    if (!pReadPipe(g_boards[board].winusb, ep, (PUCHAR)buf, len, &n, NULL)) {
        dbg_last_error = (int)GetLastError(); if (got) *got = 0; return -2;
    }
    if (got) *got = (int)n;
    return 0;
}
