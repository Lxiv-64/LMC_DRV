#include <stdio.h>
#include <string.h>
#include "shim.h"

void __cdecl shim_MIO_Verify(tagResult *r, unsigned char b);
void __cdecl shim_MIO_GetVersion(tagResult *r, unsigned char b, unsigned short v);
void __cdecl shim_MIO_GetSerialNo(tagResult *r, unsigned char b);
int __cdecl shim_MIO_EppromGetMark(unsigned char b, unsigned char *p);
int __cdecl shim_MIO_ReadEpprom(unsigned char b, void *p, unsigned long n);
int __cdecl shim_MIO_GetLmcPartNo(unsigned char b, uint16_t *a, uint16_t *c);
int __cdecl shim_MIO_ReadNxp(unsigned char b, void *p, unsigned long n);
int __cdecl shim_MIO_NxpGetDevelopNum(unsigned char b, void *p, unsigned long n);
int __cdecl shim_MIO_EleExecute(unsigned char b, char *s, void *p1, unsigned long n1, void *p2, unsigned long n2, unsigned long *out);

static void pr(const char *what, tagResult *r, int rc)
{
    printf("%-22s rc=%d code=0x%04x v1=0x%04x v2=0x%04x\n", what, rc, r->code, r->v1, r->v2);
}

int main(void)
{
    GUID g;
    tagResult st;
    uint16_t blk[6];
    int rc, ok, i;
    unsigned char ee[64], mark[8];
    uint16_t part_a = 0, part_b = 0;

    shim_get_class_guid(&g);
    printf("ifguid=%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x\n",
           (unsigned long)g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2],
           g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);

    ok = shim_MIO_Open_impl(0);
    printf("open=%d count=%d lasterr=%d\n", ok, shim_dbg_count(), shim_dbg_last_error());
    if (!ok) return 1;

    memset(&st, 0, sizeof(st));
    rc = shim_getstate_raw(0, &st);
    pr("GetState", &st, rc);

    memset(&st, 0, sizeof(st));
    rc = shim_reset_raw(0, &st);
    pr("Reset", &st, rc);

    memset(&st, 0, sizeof(st));
    shim_MIO_GetVersion(&st, 0, 0);
    pr("GetVersion", &st, 0);

    memset(&st, 0, sizeof(st));
    shim_MIO_GetSerialNo(&st, 0);
    pr("GetSerialNo", &st, 0);

    memset(&st, 0, sizeof(st));
    shim_MIO_Verify(&st, 0);
    pr("Verify", &st, 0);

    memset(&st, 0, sizeof(st));
    blk[0] = 0x25; blk[1]=blk[2]=blk[3]=blk[4]=blk[5]=0;
    rc = shim_cmd_raw(0, blk, &st);
    pr("Cmd(0x25 ReadPort)", &st, rc);

    memset(ee, 0xcc, sizeof(ee));
    rc = shim_MIO_ReadEpprom(0, ee, sizeof(ee));
    printf("ReadEpprom rc=%d data:", rc);
    for (i = 0; i < 64; i++) { if ((i % 16) == 0) printf("\n  +%02x:", i); printf(" %02x", ee[i]); }
    printf("\n");

    memset(mark, 0xcc, sizeof(mark));
    rc = shim_MIO_EppromGetMark(0, mark);
    printf("GetMark rc=%d:", rc);
    for (i = 0; i < 8; i++) printf(" %02x", mark[i]);
    printf("\n");

    rc = shim_MIO_GetLmcPartNo(0, &part_a, &part_b);
    printf("GetLmcPartNo rc=%d a=%u b=%u\n", rc, part_a, part_b);

    memset(ee, 0xcc, sizeof(ee));
    rc = shim_MIO_ReadNxp(0, ee, sizeof(ee));
    printf("ReadNxp rc=%d data:", rc);
    for (i = 0; i < 64; i++) { if ((i % 16) == 0) printf("\n  +%02x:", i); printf(" %02x", ee[i]); }
    printf("\n");

    memset(ee, 0xcc, 8);
    rc = shim_MIO_NxpGetDevelopNum(0, ee, 8);
    printf("NxpGetDevelopNum rc=%d:", rc);
    for (i = 0; i < 8; i++) printf(" %02x", ee[i]);
    printf("  (expect 00 00 00 00 04 93 38 ac)\n");

    {
        unsigned char in2[2] = { 0x10, 0x00 };
        unsigned char out2[247];
        unsigned long outlen = 0;
        memset(out2, 0xcc, sizeof(out2));
        rc = shim_MIO_EleExecute(0, "jczMod2", in2, 2, out2, sizeof(out2), &outlen);
        printf("EleExecute('jczMod2') rc=%d len=%lu data:", rc, outlen);
        for (i = 0; i < (int)outlen && i < 48; i++) printf(" %02x", out2[i]);
        printf("\n");
    }

    memset(&st, 0, sizeof(st));
    rc = shim_getstate_raw(0, &st);
    pr("GetState2", &st, rc);

    for (i = 0; i <= 4; i++) {
        memset(blk, 0, sizeof(blk));
        blk[0] = 0x1b; blk[1] = (uint16_t)i;
        rc = shim_cmd_raw(0, blk, &st);
        printf("SetLaserMode(%d): rc=%d code=0x%04x v1=0x%04x\n", i, rc, st.code, st.v1);
    }

    shim_MIO_CloseAll_impl();
    printf("closed count=%d\n", shim_dbg_count());
    return 0;
}

