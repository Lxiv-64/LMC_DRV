#include <windows.h>
#include <setupapi.h>
#include <usbioctl.h>
#include <usb.h>
#include <stdio.h>

/* f18a0e88-c30c-11d0-8815-00a0c906bed8 GUID_DEVINTERFACE_USB_HUB */
static const GUID kHubGuid = { 0xf18a0e88, 0xc30c, 0x11d0,
    { 0x88, 0x15, 0x00, 0xa0, 0xc9, 0x06, 0xbe, 0xd8 } };

int main(int argc, char **argv)
{
    HDEVINFO hdi;
    SP_DEVICE_INTERFACE_DATA did;
    DWORD idx;
    int targeted = 0;
    long cycHub = -1, cycPort = -1;
    if (argc > 1 && argv[1][0] == 'n') targeted = 1; /* 'noop' = only report */
    if (argc >= 4 && argv[1][0] == 'c') { cycHub = atol(argv[2]); cycPort = atol(argv[3]); }
    hdi = SetupDiGetClassDevsW(&kHubGuid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hdi == INVALID_HANDLE_VALUE) { printf("SetupDiGetClassDevs failed %lu\n", GetLastError()); return 1; }
    for (idx = 0; idx < 16; idx++) {
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail;
        DWORD need = 0, req = 0, port;
        HANDLE h;
        ZeroMemory(&did, sizeof(did));
        did.cbSize = sizeof(did);
        if (!SetupDiEnumDeviceInterfaces(hdi, NULL, &kHubGuid, idx, &did)) break;
        SetupDiGetDeviceInterfaceDetailW(hdi, &did, NULL, 0, &need, NULL);
        if (!need) continue;
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)malloc(need);
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(hdi, &did, detail, need, &req, NULL)) { free(detail); continue; }
        if (argc > 1 && argv[1][0] == 'l') {
            printf("hub %lu: %ls\n", idx, detail->DevicePath);
            free(detail);
            continue;
        }
        h = CreateFileW(detail->DevicePath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            printf("hub %lu open fail %lu (%ls)\n", idx, GetLastError(), detail->DevicePath);
            free(detail); continue;
        }
        if (cycHub >= 0) {
            if ((long)idx == cycHub) {
                USB_CYCLE_PORT_PARAMS cp;
                DWORD ret2 = 0;
                cp.ConnectionIndex = (ULONG)cycPort;
                cp.StatusReturned = 0;
                if (DeviceIoControl(h, IOCTL_USB_HUB_CYCLE_PORT, &cp, sizeof(cp), &cp, sizeof(cp), &ret2, NULL))
                    printf("cycle hub %lu port %lu OK (status=%lu)\n", idx, cycPort, cp.StatusReturned);
                else
                    printf("cycle hub %lu port %lu FAIL err=%lu\n", idx, cycPort, GetLastError());
            }
            CloseHandle(h); free(detail); continue;
        }
        for (port = 1; port <= 15; port++) {
            unsigned char buf[sizeof(USB_NODE_CONNECTION_INFORMATION_EX) + 16 * sizeof(USB_PIPE_INFO) + 16];
            USB_NODE_CONNECTION_INFORMATION_EX *ci = (USB_NODE_CONNECTION_INFORMATION_EX *)buf;
            DWORD ret = 0;
            ZeroMemory(buf, sizeof(buf));
            ci->ConnectionIndex = port;
            if (!DeviceIoControl(h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX, ci, sizeof(buf),
                                 ci, sizeof(buf), &ret, NULL)) continue;
            if (ci->ConnectionStatus != 0 /*DeviceConnected*/) continue;
            printf("hub %lu port %lu: VID_%04X PID_%04X raw:", idx, port,
                   ci->DeviceDescriptor.idVendor, ci->DeviceDescriptor.idProduct);
            { int _i; for (_i = 0; _i < 32; _i++) printf(" %02x", buf[_i]); printf("\n"); }
            if (ci->DeviceDescriptor.idVendor == 0x9588 &&
                (ci->DeviceDescriptor.idProduct == 0x9980 || ci->DeviceDescriptor.idProduct == 0x9899)) {
                if (targeted) { printf("  (report only)\n"); continue; }
                {
                    USB_CYCLE_PORT_PARAMS cp;
                    DWORD ret2 = 0;
                    cp.ConnectionIndex = port;
                    cp.StatusReturned = 0;
                    if (DeviceIoControl(h, IOCTL_USB_HUB_CYCLE_PORT, &cp, sizeof(cp), &cp, sizeof(cp), &ret2, NULL))
                        printf("  cycle port OK (status=%lu)\n", cp.StatusReturned);
                    else
                        printf("  cycle port FAIL err=%lu\n", GetLastError());
                }
            }
        }
        CloseHandle(h);
        free(detail);
    }
    SetupDiDestroyDeviceInfoList(hdi);
    return 0;
}
