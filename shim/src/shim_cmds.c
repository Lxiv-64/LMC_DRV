#include "shim.h"
#include <string.h>

extern board_t g_boards[8];
extern int g_sim;
extern uint16_t g_last_blk[6];
void shim_log(const char *fmt, ...);
int __cdecl shim_xfer_write(int board, unsigned char ep, const void *buf, unsigned long len);
int __cdecl shim_xfer_read(int board, unsigned char ep, void *buf, unsigned long len, int *got);

#define MAX_BOARDS 8
#define PIPE_CMD_OUT   0x02
#define PIPE_RESULT_IN 0x88
#define PIPE_EP81_IN   0x81
#define PIPE_EP01_OUT  0x01

/* RUN_COMMAND: 12-byte block -> EP 0x02, then 8 bytes from EP 0x88 (except cmd 0x10/0x3b) */
int __cdecl shim_cmd_raw(uint8_t board, const uint16_t blk[6], tagResult *r)
{
    uint8_t resp[8];
    int got = 0, rc = 0;
    if (r) { r->code = 0; r->v1 = 0; r->v2 = 0; }
    if (g_sim) {
        if (r) r->code = (blk && (blk[0] == 9 || blk[0] == 10)) ? 0 : 0x22;
        return 0;
    }
    if (board >= MAX_BOARDS || !g_boards[board].used) { if (r) r->code = 0x65; return 0; }
    if (!blk) return -1;
    shim_lock();
    memcpy(g_last_blk, blk, 12);
    shim_log("cmd b=%u blk=%04x %04x %04x %04x %04x %04x\n", board, blk[0], blk[1], blk[2], blk[3], blk[4], blk[5]);
    if (shim_xfer_write(board, PIPE_CMD_OUT, g_last_blk, 12) < 0) { if (r) r->code = 1; shim_log("cmd write FAIL err=%d\n", shim_dbg_last_error()); rc = -1; goto out; }
    if (blk[0] == 0x10 || blk[0] == 0x3b) { if (r) r->code = 0; goto out; }
    ZeroMemory(resp, sizeof(resp));
    if (shim_xfer_read(board, PIPE_RESULT_IN, resp, 8, &got) < 0) { if (r) r->code = 1; shim_log("cmd read FAIL err=%d\n", shim_dbg_last_error()); rc = -2; goto out; }
    shim_log("cmd resp=%02x%02x %02x%02x %02x%02x %02x%02x\n", resp[0],resp[1],resp[2],resp[3],resp[4],resp[5],resp[6],resp[7]);
    if (r) memcpy(r, resp, 6);
out:
    shim_unlock();
    return rc;
}

/* 0x99982010 GetLmcState: fixed cmd=7 block, answer = {0, resp[6..7], 0} */
int __cdecl shim_getstate_raw(uint8_t board, tagResult *r)
{
    uint16_t blk[6];
    uint8_t resp[8];
    int got = 0, rc = 0;
    if (r) { r->code = 0; r->v1 = 0; r->v2 = 0; }
    if (g_sim) { if (r) r->code = 0x22; return 0; }
    if (board >= MAX_BOARDS || !g_boards[board].used) { if (r) r->code = 0x65; return 0; }
    shim_lock();
    ZeroMemory(blk, sizeof(blk));
    blk[0] = 7;
    memcpy(g_last_blk, blk, 12);
    if (shim_xfer_write(board, PIPE_CMD_OUT, blk, 12) < 0) { if (r) r->code = 1; shim_log("state write FAIL err=%d\n", shim_dbg_last_error()); rc = -1; goto out; }
    ZeroMemory(resp, sizeof(resp));
    if (shim_xfer_read(board, PIPE_RESULT_IN, resp, 8, &got) < 0) { if (r) r->code = 1; shim_log("state read FAIL err=%d\n", shim_dbg_last_error()); rc = -2; goto out; }
    if (r) { r->code = 0; r->v1 = (uint16_t)(resp[6] | (resp[7] << 8)); r->v2 = 0; }
out:
    shim_unlock();
    return rc;
}

/* reset = RUN_COMMAND {3,0,0,0,0,0} */
int __cdecl shim_reset_raw(uint8_t board, tagResult *r)
{
    uint16_t blk[6];
    ZeroMemory(blk, sizeof(blk));
    blk[0] = 3;
    return shim_cmd_raw(board, blk, r);
}

/* 0x99982018 MIO_WriteCmdBuf: 0xC00 -> EP 0x02, cmd 0x19 x100, read x1000 */
int __cdecl shim_writecmdbuf_raw(uint8_t board, const void *buf, tagResult *r)
{
    uint16_t blk[6];
    uint8_t resp[8];
    int i, got = 0, rc = 0;
    if (r) { r->code = 0; r->v1 = 0; r->v2 = 0; }
    if (board >= MAX_BOARDS || !g_boards[board].used) { if (r) r->code = 0x65; return 0; }
    if (!buf) return -1;
    shim_lock();
    if (shim_xfer_write(board, PIPE_CMD_OUT, buf, 0xC00) < 0) { if (r) r->code = 1; rc = -1; goto out; }
    memcpy(blk, g_last_blk, 12);
    blk[0] = 0x19;
    for (i = 0; i < 100; i++) {
        if (shim_xfer_write(board, PIPE_CMD_OUT, blk, 12) >= 0) break;
    }
    if (i == 100) { if (r) r->code = 1; rc = -2; goto out; }
    for (i = 0; i < 1000; i++) {
        ZeroMemory(resp, sizeof(resp));
        if (shim_xfer_read(board, PIPE_RESULT_IN, resp, 8, &got) >= 0) break;
    }
    if (i == 1000) { if (r) r->code = 1; rc = -3; goto out; }
    if (r) memcpy(r, resp, 6);
out:
    shim_unlock();
    return rc;
}

/* 0x99982020 MIO_TransferDataZ: 0xC00 -> EP 0x02, answer {0,0,0} */
int __cdecl shim_transferdataz_raw(uint8_t board, const void *buf, uint32_t len, tagResult *r)
{
    int rc = 0;
    if (r) { r->code = 0; r->v1 = 0; r->v2 = 0; }
    if (board >= MAX_BOARDS || !g_boards[board].used) { if (r) r->code = 0x65; return 0; }
    if (len != 0xC00 || !buf) { if (r) r->code = 2; return -1; }
    shim_lock();
    if (shim_xfer_write(board, PIPE_CMD_OUT, buf, 0xC00) < 0) { if (r) r->code = 1; rc = -1; }
    shim_unlock();
    return rc;
}
