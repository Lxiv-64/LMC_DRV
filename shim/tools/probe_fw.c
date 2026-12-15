#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
#include <string.h>

typedef struct { UCHAR RequestType, Request; USHORT Value, Index, Length; } SETUP;
typedef BOOL (WINAPI *P_Init)(HANDLE, void **);
typedef BOOL (WINAPI *P_Ctrl)(void *, SETUP, PUCHAR, ULONG, PULONG, LPOVERLAPPED);

static const GUID kGuid = { 0x76650bf0, 0x545c, 0x4b30,
    { 0xb6, 0x52, 0xf6, 0x29, 0x91, 0xfc, 0x89, 0xe9 } };

int main(void)
{
    HDEVINFO hdi;
    SP_DEVICE_INTERFACE_DATA did;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *det;
    DWORD need = 0, req = 0, n = 0;
    HANDLE h = INVALID_HANDLE_VALUE;
    void *wu = NULL;
    HMODULE hm = LoadLibraryA("winusb.dll");
    P_Init pInit = (P_Init)GetProcAddress(hm, "WinUsb_Initialize");
    P_Ctrl pCtrl = (P_Ctrl)GetProcAddress(hm, "WinUsb_ControlTransfer");
    SETUP sp;
    unsigned char b[64];
    DWORD idx;
    DWORD err;

    hdi = SetupDiGetClassDevsW(&kGuid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hdi == INVALID_HANDLE_VALUE) { printf("enum fail\n"); return 1; }
    for (idx = 0; idx < 8; idx++) {
        ZeroMemory(&did, sizeof(did)); did.cbSize = sizeof(did);
        if (!SetupDiEnumDeviceInterfaces(hdi, NULL, &kGuid, idx, &did)) break;
        SetupDiGetDeviceInterfaceDetailW(hdi, &did, NULL, 0, &need, NULL);
        det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)malloc(need);
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(hdi, &did, det, need, &req, NULL)) { free(det); continue; }
        printf("if[%lu] %ls\n", idx, det->DevicePath);
        if (wcsstr(det->DevicePath, L"pid_9980") || wcsstr(det->DevicePath, L"PID_9980")) {
            h = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
            printf("  CreateFile=%p err=%lu\n", (void *)h, GetLastError());
            if (h != INVALID_HANDLE_VALUE && pInit(h, &wu)) printf("  WinUsb_Initialize ok wu=%p\n", wu);
        }
        free(det);
        if (wu) break;
    }
    SetupDiDestroyDeviceInfoList(hdi);
    if (!wu) { printf("no loader device interface opened\n"); return 1; }

    memset(b, 0, sizeof(b));
    memset(&sp, 0, sizeof(sp));
    sp.RequestType = 0x40; sp.Request = 0xA0; sp.Value = 0xE600; sp.Index = 0; sp.Length = 1;
    b[0] = 1; n = 0xdeadbeef;
    err = 0; SetLastError(err);
    { BOOL r = pCtrl(wu, sp, b, 1, &n, NULL); printf("INIT  r=%d n=%lu err=%lu\n", r, n, GetLastError()); }

    b[0]=0; b[1]=1; b[2]=2; b[3]=2; b[4]=3; b[5]=3; b[6]=4; b[7]=4; b[8]=5; b[9]=5;
    memset(&sp, 0, sizeof(sp));
    sp.RequestType = 0x40; sp.Request = 0xA0; sp.Value = 0x0E42; sp.Index = 0; sp.Length = 10;
    n = 0xdeadbeef;
    { BOOL r = pCtrl(wu, sp, b, 10, &n, NULL); printf("CHUNK(0e42,len10) r=%d n=%lu err=%lu\n", r, n, GetLastError()); }

    /* variant: setup.Length = 0 */
    sp.Length = 0; n = 0xdeadbeef;
    { BOOL r = pCtrl(wu, sp, b, 10, &n, NULL); printf("CHUNK(len0,len10) r=%d n=%lu err=%lu\n", r, n, GetLastError()); }

    /* variant: value byteswapped */
    sp.Length = 10; sp.Value = 0x420E; n = 0xdeadbeef;
    { BOOL r = pCtrl(wu, sp, b, 10, &n, NULL); printf("CHUNK(420e,len10) r=%d n=%lu err=%lu\n", r, n, GetLastError()); }

    if (wu) { HMODULE hm2 = LoadLibraryA("winusb.dll"); (void)hm2; }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return 0;
}
