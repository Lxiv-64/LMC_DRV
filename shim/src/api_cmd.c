#include "shim.h"
#include <string.h>

void shim_log(const char *fmt, ...);

tagResult * __cdecl shim_wrap_cmd(tagResult *r, unsigned char board, uint16_t cmd,
                                  uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint16_t e)
{
    uint16_t blk[6];
    shim_log("wrap b=%u cmd=%04x %04x %04x %04x %04x %04x\n", board, cmd, a, b, c, d, e);
    blk[0] = cmd; blk[1] = a; blk[2] = b; blk[3] = c; blk[4] = d; blk[5] = e;
    shim_cmd_raw(board, blk, r);
    if (r) shim_log("  -> code=%04x v1=%04x v2=%04x\n", r->code, r->v1, r->v2);
    return r;
}
#define wrap shim_wrap_cmd

/* --- open/close/identity --- */
GUID * __cdecl shim_MIO_GetClassGUID(GUID *ret)
{
    shim_log("MIO_GetClassGUID\n");
    shim_get_class_guid(ret);
    return ret;
}
void * __cdecl shim_MIO_GetDevHandle(int board) { shim_log("MIO_GetDevHandle b=%d\n", board); return shim_MIO_GetDevHandle_impl(board); }
int __cdecl shim_MIO_Open(int flag) { int r; shim_log("MIO_Open flag=%d\n", flag); r = shim_MIO_Open_impl(flag); shim_log("MIO_Open -> %d\n", r); return r; }
int __cdecl shim_MIO_OpenNewDev(void) { int r; shim_log("MIO_OpenNewDev\n"); r = shim_MIO_OpenNewDev_impl(); shim_log("MIO_OpenNewDev -> %d\n", r); return r; }
void __cdecl shim_MIO_Close(int board) { shim_log("MIO_Close b=%d\n", board); shim_MIO_Close_impl(board); }
void __cdecl shim_MIO_CloseNone(void) { shim_log("MIO_Close()\n"); shim_MIO_CloseAll_impl(); }

tagResult * __cdecl shim_MIO_GetLmcInfo(tagResult *ret, uint16_t *out)
{
    uint16_t map[8];
    int i;
    shim_log("MIO_GetLmcInfo out=%p\n", (void *)out);
    if (ret) { ret->code = 0; ret->v1 = 0; ret->v2 = 0; }
    shim_info_map(map);
    if (out) for (i = 0; i < 8; i++) out[i] = map[i];
    shim_log("  map=%u,%u,%u,%u,%u,%u,%u,%u\n", map[0], map[1], map[2], map[3],
             map[4], map[5], map[6], map[7]);
    return ret;
}

/* --- core commands --- */
tagResult * __cdecl shim_MIO_GetState(tagResult *ret, unsigned char board)
{
    shim_log("MIO_GetState b=%u\n", board);
    shim_getstate_raw(board, ret);
    if (ret) shim_log("  state code=%04x v1=%04x v2=%04x\n", ret->code, ret->v1, ret->v2);
    return ret;
}

tagResult * __cdecl shim_MIO_Cmd(tagResult *ret, unsigned char board, uint16_t cmd,
                                 uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint16_t e)
{
    shim_log("MIO_Cmd b=%u cmd=%04x args=%04x %04x %04x %04x %04x\n", board, cmd, a, b, c, d, e);
    wrap(ret, board, cmd, a, b, c, d, e);
    if (ret) shim_log("  -> code=%04x v1=%04x v2=%04x\n", ret->code, ret->v1, ret->v2);
    return ret;
}

tagResult * __cdecl shim_MIO_NewCmd(tagResult *ret, unsigned char board, uint16_t *p, unsigned long n)
{
    uint16_t blk[6];
    shim_log("MIO_NewCmd b=%u n=%lu\n", board, n);
    ZeroMemory(blk, sizeof(blk));
    if (p) memcpy(blk, p, n > 12 ? 12 : n);
    shim_cmd_raw(board, blk, ret);
    return ret;
}

tagResult * __cdecl shim_MIO_Reset(tagResult *ret, unsigned char board)
{
    shim_log("MIO_Reset b=%u\n", board);
    shim_reset_raw(board, ret);
    if (ret) shim_log("  reset code=%04x v1=%04x v2=%04x\n", ret->code, ret->v1, ret->v2);
    return ret;
}

tagResult * __cdecl shim_MIO_WriteCmdBuf(tagResult *ret, unsigned char board, void *buf)
{
    shim_log("MIO_WriteCmdBuf b=%u\n", board);
    shim_writecmdbuf_raw(board, buf, ret);
    return ret;
}

tagResult * __cdecl shim_MIO_TransferDataZ(tagResult *ret, unsigned char board, uint16_t *p, unsigned long n)
{
    shim_log("MIO_TransferDataZ b=%u n=%lu\n", board, n);
    shim_transferdataz_raw(board, p, (uint32_t)n, ret);
    return ret;
}

