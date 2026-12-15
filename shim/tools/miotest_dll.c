#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "shim.h"

typedef GUID * (__cdecl *P_GetClassGUID)(GUID *);
typedef int  (__cdecl *P_Open)(int);
typedef void (__cdecl *P_Close)(void);
typedef tagResult * (__cdecl *P_GetState)(tagResult *, unsigned char);
typedef tagResult * (__cdecl *P_Cmd)(tagResult *, unsigned char, unsigned short,
                              unsigned short, unsigned short, unsigned short,
                              unsigned short, unsigned short);
typedef tagResult * (__cdecl *P_Reset)(tagResult *, unsigned char);
typedef tagResult * (__cdecl *P_GetSerialNo)(tagResult *, unsigned char);
typedef tagResult * (__cdecl *P_GetLmcInfo)(tagResult *, unsigned short *);
typedef tagResult * (__cdecl *P_EnableLaser)(tagResult *, unsigned char);

int main(void)
{
    HMODULE h = LoadLibraryA("LMCMIO.dll");
    P_GetClassGUID pGuid;
    P_Open pOpen;
    P_Close pClose;
    P_GetState pState;
    P_Cmd pCmd;
    P_Reset pReset;
    P_GetLmcInfo pInfo;
    P_EnableLaser pEn;
    P_GetSerialNo pSer;
    GUID g;
    GUID *pg;
    tagResult st;
    tagResult *pr;
    uint16_t map[8];

    if (!h) { printf("LoadLibrary failed err=%lu\n", GetLastError()); return 1; }
    pGuid  = (P_GetClassGUID) GetProcAddress(h, "?MIO_GetClassGUID@@YA?AU_GUID@@XZ");
    pOpen  = (P_Open)  GetProcAddress(h, "?MIO_Open@@YAHH@Z");
    pClose = (P_Close) GetProcAddress(h, "?MIO_Close@@YAXXZ");
    pState = (P_GetState) GetProcAddress(h, "?MIO_GetState@@YA?AUtagResult@@E@Z");
    pCmd   = (P_Cmd)   GetProcAddress(h, "?MIO_Cmd@@YA?AUtagResult@@EGGGGGG@Z");
    pReset = (P_Reset) GetProcAddress(h, "?MIO_Reset@@YA?AUtagResult@@E@Z");
    pSer   = (P_GetSerialNo) GetProcAddress(h, "?MIO_GetSerialNo@@YA?AUtagResult@@E@Z");
    pInfo  = (P_GetLmcInfo) GetProcAddress(h, "?MIO_GetLmcInfo@@YA?AUtagResult@@QAG@Z");
    pEn    = (P_EnableLaser) GetProcAddress(h, "?MIO_EnableLaser@@YA?AUtagResult@@E@Z");
    printf("procs guid=%p open=%p close=%p state=%p cmd=%p reset=%p ser=%p info=%p en=%p\n",
           (void *)pGuid, (void *)pOpen, (void *)pClose, (void *)pState,
           (void *)pCmd, (void *)pReset, (void *)pSer, (void *)pInfo, (void *)pEn);
    if (!pGuid || !pOpen || !pState || !pCmd || !pReset || !pInfo || !pSer) return 2;

    pg = pGuid(&g);
    printf("GetClassGUID ret=%p (expect %p) guid=%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x\n",
           (void *)pg, (void *)&g, (unsigned long)g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1],
           g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);

    printf("open=%d\n", pOpen(0));

    memset(&st, 0, sizeof(st));
    pr = pState(&st, 0);
    printf("GetState   EAX=%p (expect %p) code=0x%04x v1=0x%04x v2=0x%04x\n",
           (void *)pr, (void *)&st, st.code, st.v1, st.v2);

    memset(&st, 0, sizeof(st));
    pr = pReset(&st, 0);
    printf("Reset      EAX=%p code=0x%04x v1=0x%04x v2=0x%04x\n", (void *)pr, st.code, st.v1, st.v2);

    memset(&st, 0, sizeof(st));
    pr = pCmd(&st, 0, 0x25, 0, 0, 0, 0, 0);
    printf("ReadPort   EAX=%p code=0x%04x v1=0x%04x v2=0x%04x\n", (void *)pr, st.code, st.v1, st.v2);

    memset(&st, 0, sizeof(st));
    pr = pSer(&st, 0);
    printf("GetSerialNo EAX=%p code=0x%04x v1=0x%04x v2=0x%04x\n", (void *)pr, st.code, st.v1, st.v2);

    memset(map, 0, sizeof(map));
    memset(&st, 0, sizeof(st));
    pr = pInfo(&st, map);
    printf("GetLmcInfo EAX=%p (expect %p) code=0x%04x map=%u,%u,%u,%u,%u,%u,%u,%u\n",
           (void *)pr, (void *)&st, st.code, map[0], map[1], map[2], map[3], map[4], map[5], map[6], map[7]);

    if (pClose) pClose();
    FreeLibrary(h);
    return 0;
}
