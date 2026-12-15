#include <windows.h>
#include <setupapi.h>
#include <stdio.h>

static const GUID kGuid = { 0x76650bf0, 0x545c, 0x4b30,
    { 0xb6, 0x52, 0xf6, 0x29, 0x91, 0xfc, 0x89, 0xe9 } };

int main(void)
{
    HDEVINFO hdi;
    SP_DEVICE_INTERFACE_DATA did;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
    DWORD i, need = 0, req = 0;
    HANDLE h;
    HMODULE hm;

    hm = LoadLibraryA("winusb.dll");
    printf("winusb.dll loaded=%p err=%lu\n", (void *)hm, GetLastError());
    if (hm) {
        printf("WinUsb_Initialize=%p\n", (void *)GetProcAddress(hm, "WinUsb_Initialize"));
    }

    hdi = SetupDiGetClassDevsW(&kGuid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    printf("hdi=%p err=%lu\n", (void *)hdi, GetLastError());
    if (hdi == INVALID_HANDLE_VALUE) return 1;
    for (i = 0; i < 4; i++) {
        ZeroMemory(&did, sizeof(did));
        did.cbSize = sizeof(did);
        if (!SetupDiEnumDeviceInterfaces(hdi, NULL, &kGuid, i, &did)) {
            printf("enum[%lu] fail err=%lu\n", i, GetLastError());
            break;
        }
        need = 0;
        SetupDiGetDeviceInterfaceDetailW(hdi, &did, NULL, 0, &need, NULL);
        printf("enum[%lu] ok need=%lu err=%lu\n", i, need, GetLastError());
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need);
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(hdi, &did, detail, need, &req, NULL)) {
            printf("detail fail err=%lu cbSize=%lu\n", GetLastError(), (unsigned long)detail->cbSize);
            HeapFree(GetProcessHeap(), 0, detail);
            continue;
        }
        printf("path=%ls\n", detail->DevicePath);
        h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
        printf("CreateFileW(OVERLAPPED)=%p err=%lu\n", (void *)h, GetLastError());
        if (h != INVALID_HANDLE_VALUE) {
            void *wu = NULL;
            BOOL b = hm ? ((BOOL (WINAPI *)(HANDLE, void **))GetProcAddress(hm, "WinUsb_Initialize"))(h, &wu) : 0;
            printf("WinUsb_Initialize=%d wu=%p err=%lu\n", b, wu, GetLastError());
            CloseHandle(h);
        }
        h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, 0, NULL);
        printf("CreateFileW(0)=%p err=%lu\n", (void *)h, GetLastError());
        if (h != INVALID_HANDLE_VALUE) {
            void *wu = NULL;
            BOOL b = hm ? ((BOOL (WINAPI *)(HANDLE, void **))GetProcAddress(hm, "WinUsb_Initialize"))(h, &wu) : 0;
            printf("WinUsb_Initialize(0)=%d wu=%p err=%lu\n", b, wu, GetLastError());
            CloseHandle(h);
        }
        HeapFree(GetProcessHeap(), 0, detail);
    }
    SetupDiDestroyDeviceInfoList(hdi);
    return 0;
}
