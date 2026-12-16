#include "shim.h"
#include <string.h>

void shim_log(const char *fmt, ...);
int __cdecl shim_xfer_write(int board, unsigned char ep, const void *buf, unsigned long len);
int __cdecl shim_xfer_read(int board, unsigned char ep, void *buf, unsigned long len, int *got);
tagResult * __cdecl shim_wrap_cmd(tagResult *r, unsigned char board, uint16_t cmd,
                                  uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint16_t e);

#define EP01_OUT 0x01
#define EP81_IN  0x81

/* Driver-side wire sequences ported from Lmcv2u.sys:
   FUN_00011fe0 (read EEPROM): 4 bytes {07 00 01 00} -> EP 0x01, then 64 bytes <- EP 0x81
   FUN_00011cf0 (write EEPROM): 14 bytes {07 00 00 00 <payload10>} -> EP 0x01,
                                then up to 3 x 8-byte replies <- EP 0x81 (expect w0=7,w1=0,w2=0) */
static int ee_read40(unsigned char b, void *out)
{
    unsigned char cmd[4] = { 0x07, 0x00, 0x01, 0x00 };
    int got = 0, ok = 0;
    shim_lock();
    if (shim_xfer_write(b, EP01_OUT, cmd, 4) >= 0)
        if (shim_xfer_read(b, EP81_IN, out, 0x40, &got) >= 0) ok = (got > 0);
    shim_unlock();
    return ok;
}

static int ee_write10(unsigned char b, const unsigned char payload[10])
{
    unsigned char cmd[14];
    unsigned char resp[8];
    int i, got = 0;
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;   /* hardware write disabled by default */
    shim_lock();
    cmd[0] = 0x07; cmd[1] = 0; cmd[2] = 0; cmd[3] = 0;
    memcpy(cmd + 4, payload, 10);
    if (shim_xfer_write(b, EP01_OUT, cmd, 14) < 0) { shim_unlock(); return 0; }
    for (i = 0; i < 3; i++) {
        ZeroMemory(resp, sizeof(resp));
        if (shim_xfer_read(b, EP81_IN, resp, 8, &got) < 0) { shim_unlock(); return 0; }
        if (resp[0] == 0x07 && resp[1] == 0x00 && resp[2] == 0x00 && resp[3] == 0x00) {
            int ok = (resp[4] == 0 && resp[5] == 0) ? 1 : 0;
            shim_unlock();
            return ok;
        }
    }
    shim_unlock();
    return 0;
}

/* --- EEPROM / NXP --- */
int __cdecl shim_MIO_ReadEpprom(unsigned char b, void *p, unsigned long n)
{
    int ok;
    shim_log("MIO_ReadEpprom b=%u n=%lu\n", b, n);
    if (!p || n == 0) return 1;
    if (n < 0x40) return 0;
    ok = ee_read40(b, p);
    shim_log("  read40 ok=%d first=%02x %02x %02x %02x last=%02x\n", ok,
             ((unsigned char *)p)[0], ((unsigned char *)p)[1], ((unsigned char *)p)[2],
             ((unsigned char *)p)[3], ((unsigned char *)p)[0x3f]);
    return 1;
}

int __cdecl shim_MIO_ReadAllEpprom(unsigned char b, void *p, unsigned long n)
{
    shim_log("MIO_ReadAllEpprom b=%u n=%lu\n", b, n);
    if (!p || n == 0) return 1;
    if (n < 0x40) return 0;
    ee_read40(b, p);
    return 1;
}

int __cdecl shim_MIO_WriteEpprom(unsigned char b, void *p, unsigned long n)
{
    unsigned char payload[10];
    shim_log("MIO_WriteEpprom b=%u n=%lu%s\n", b, n, LMC_ALLOW_EEPROM_WRITES ? "" : " [blocked]");
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;
    if (!p || n == 0) return 1;
    if (n < 9) return 0;
    ZeroMemory(payload, sizeof(payload));
    memcpy(payload, p, n < 10 ? (size_t)n : 10);
    return ee_write10(b, payload);
}

int __cdecl shim_MIO_ModifyEpprom(unsigned char b)
{
    static const unsigned char payload[10] = { 0x20, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0xff };
    shim_log("MIO_ModifyEpprom b=%u%s\n", b, LMC_ALLOW_EEPROM_WRITES ? "" : " [blocked]");
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;
    return ee_write10(b, payload);
}

int __cdecl shim_MIO_EarseEpprom(unsigned char b)
{
    static const unsigned char payload[10] = { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    shim_log("MIO_EarseEpprom b=%u%s\n", b, LMC_ALLOW_EEPROM_WRITES ? "" : " [blocked]");
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;
    return ee_write10(b, payload);
}

int __cdecl shim_MIO_EppromSetMark(unsigned char b, unsigned char *p)
{
    unsigned char payload[10];
    shim_log("MIO_EppromSetMark b=%u%s\n", b, LMC_ALLOW_EEPROM_WRITES ? "" : " [blocked]");
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;
    if (!p) return 0;
    payload[0] = 0x10;
    memcpy(payload + 1, p, 8);
    payload[9] = 0xff;
    return ee_write10(b, payload);
}

int __cdecl shim_MIO_EppromGetMark(unsigned char b, unsigned char *p)
{
    unsigned char raw[0x40];
    int ok;
    shim_log("MIO_EppromGetMark b=%u\n", b);
    if (!p) return 0;
    ZeroMemory(raw, sizeof(raw));
    ok = ee_read40(b, raw);
    if (!ok || raw[0x3f] == 0) {
        memset(p, 0xff, 8);
    } else {
        memcpy(p, raw + 16, 8);
    }
    shim_log("  mark=%02x %02x %02x %02x %02x %02x %02x %02x\n",
             p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    return 1;
}

int __cdecl shim_MIO_EppromSetTimeStamp(unsigned char b) { shim_log("MIO_EppromSetTimeStamp b=%u (unsupported by Lmcv2u)\n", b); return 0; }

/* ReadNxp (0x999820c4): 4 bytes {09 00 00 00} -> EP 0x01, then 64 bytes <- EP 0x81 */
int __cdecl shim_MIO_ReadNxp(unsigned char b, void *p, unsigned long n)
{
    unsigned char cmd[4] = { 0x09, 0x00, 0x00, 0x00 };
    int got = 0;
    shim_log("MIO_ReadNxp b=%u n=%lu\n", b, n);
    if (!p || n == 0) return 1;
    if (n < 0x40) return 0;
    shim_lock();
    if (shim_xfer_write(b, EP01_OUT, cmd, 4) >= 0)
        shim_xfer_read(b, EP81_IN, p, 0x40, &got);
    shim_unlock();
    shim_log("  nxp got=%d first=%02x %02x %02x %02x\n", got,
             ((unsigned char *)p)[0], ((unsigned char *)p)[1],
             ((unsigned char *)p)[2], ((unsigned char *)p)[3]);
    return 1;
}

/* WriteNxp (0x999820c0 / FUN_00012cb0): input 0x42 bytes; w0 must be 8; length at +0x40 < 0x41.
   Sends <len> bytes to EP 0x01, reads 8-byte replies up to 3 times expecting echo of w0 and byte2. */
int __cdecl shim_MIO_WriteNxp(unsigned char b, void *p, unsigned long n)
{
    unsigned char *buf = (unsigned char *)p;
    unsigned char resp[8];
    unsigned int len;
    int i, got = 0;
    shim_log("MIO_WriteNxp b=%u n=%lu\n", b, n);
    if (!p || n != 0x42) return 0;
    if ((uint16_t)(buf[0] | (buf[1] << 8)) != 8) { shim_log("  bad w0\n"); return 0; }
    len = (unsigned int)(buf[0x40] | (buf[0x41] << 8));
    if (len >= 0x41) { shim_log("  bad len %u\n", len); return 0; }
    shim_lock();
    if (shim_xfer_write(b, EP01_OUT, buf, len) < 0) { shim_unlock(); return 0; }
    for (i = 0; i < 10; i++) {
        ZeroMemory(resp, sizeof(resp));
        if (shim_xfer_read(b, EP81_IN, resp, 8, &got) < 0) { shim_unlock(); return 0; }
        shim_log("  nxpw resp=%02x%02x %02x%02x %02x%02x %02x%02x\n",
                 resp[0], resp[1], resp[2], resp[3], resp[4], resp[5], resp[6], resp[7]);
        if ((uint16_t)(resp[0] | (resp[1] << 8)) == 8 && resp[2] == buf[2]) { shim_unlock(); return 1; }
    }
    shim_unlock();
    return 0;
}

/* NxpGetDevelopNum: send fixed 0x42-byte request via WriteNxp, sleep 50ms, ReadNxp(0x40),
   require first word == 0x12, return bytes [2..9] of the reply as 8-byte develop number. */
int __cdecl shim_MIO_NxpGetDevelopNum(unsigned char b, void *p, unsigned long n)
{
    unsigned char req[0x42];
    unsigned char rsp[0x40];
    unsigned int gotw;
    int attempt;
    shim_log("MIO_NxpGetDevelopNum b=%u n=%lu\n", b, n);
    if (!p || n <= 7) return 0;
    ZeroMemory(req, sizeof(req));
    req[0] = 0x08; req[1] = 0x00;                 /* word 0x0008 */
    req[2] = 0x00;
    req[3] = 0x08; req[4] = 0x00;                 /* word 0x0008 */
    req[5] = 0xa0; req[6] = 0x68;                 /* word 0x68a0 */
    req[11] = 0x10; req[12] = 0x00;               /* word 0x0010 */
    req[0x40] = 0x0d; req[0x41] = 0x00;           /* length 13 */
    for (attempt = 0; attempt < 5; attempt++) {
        if (!shim_MIO_WriteNxp(b, req, sizeof(req))) {
            shim_log("  WriteNxp failed (attempt %d)\n", attempt);
            Sleep(100);
            continue;
        }
        Sleep(50);
        ZeroMemory(rsp, sizeof(rsp));
        if (!shim_MIO_ReadNxp(b, rsp, sizeof(rsp))) return 0;
        gotw = (unsigned int)(rsp[0] | (rsp[1] << 8));
        shim_log("  nxp devnum hdr=%04x data=%02x %02x %02x %02x %02x %02x %02x %02x\n",
                 gotw, rsp[2], rsp[3], rsp[4], rsp[5], rsp[6], rsp[7], rsp[8], rsp[9]);
        if (gotw == 0x12) {
            memcpy(p, rsp + 2, 8);
            return 1;
        }
        Sleep(150);   /* NXP may not answer properly right after firmware upload */
    }
    return 0;
}

int __cdecl shim_MIO_GetLmcPartNo(unsigned char b, uint16_t *a, uint16_t *c)
{
    unsigned char m[8];
    shim_log("MIO_GetLmcPartNo b=%u\n", b);
    if (!shim_MIO_EppromGetMark(b, m)) return 0;
    if (a) *a = (uint16_t)(m[0] | (m[1] << 8));
    if (c) *c = (uint16_t)(m[2] | (m[3] << 8));
    return 1;
}

int __cdecl shim_MIO_SetLmcPartNo(unsigned char b, uint16_t a, uint16_t c)
{
    unsigned char m[8];
    shim_log("MIO_SetLmcPartNo b=%u a=%u c=%u%s\n", b, a, c, LMC_ALLOW_EEPROM_WRITES ? "" : " [blocked]");
    if (!LMC_ALLOW_EEPROM_WRITES) return 0;
    ZeroMemory(m, sizeof(m));
    m[0] = (unsigned char)(a & 0xff); m[1] = (unsigned char)(a >> 8);
    m[2] = (unsigned char)(c & 0xff); m[3] = (unsigned char)(c >> 8);
    return shim_MIO_EppromSetMark(b, m);
}

/* --- hardware verify / enable: driver only compares fixed 16-byte ID with its table --- */
tagResult * __cdecl shim_MIO_Verify(tagResult *r, unsigned char b)
{
    static const unsigned char id[16] = {
        0x12, 0xd6, 0xcb, 0xb3, 0xdf, 0x79, 0x92, 0x47,
        0x82, 0xd4, 0xd6, 0x65, 0x1d, 0xc4, 0xee, 0x75
    };
    shim_log("MIO_Verify b=%u (id matches driver gJCZID)\n", b);
    if (r) { r->code = 0; r->v1 = 0; r->v2 = 0; }
    (void)id;
    return r;
}

/* --- list / axis helpers --- */
tagResult * __cdecl shim_MIO_SetFlyRes(tagResult *r, unsigned char b, uint16_t a, uint16_t c, uint16_t d, uint16_t e, uint16_t f)
{
    shim_log("MIO_SetFlyRes b=%u\n", b);
    shim_wrap_cmd(r, b, 0x32, a, c, d, e, f);
    return r;
}

tagResult * __cdecl shim_MIO_WriteCorTable(tagResult *r, unsigned char b, int n, void *t)
{
    int row, col;
    uint16_t (*tab)[2] = (uint16_t (*)[2])t;
    tagResult st;
    shim_log("MIO_WriteCorTable b=%u n=%d t=%p\n", b, n, t);
    shim_wrap_cmd(&st, b, 0x15, (t != 0) ? 1 : 0, 0, 0, 0, 0);
    if (r) *r = st;
    if (st.code != 0 || !t) return r;   /* matches LMCMIO: (short)code == 0 && table != null */
    for (row = 0; row < 65; row++) {
        for (col = 0; col < 65; col++) {
            int idx = row * 65 + col;
            if (idx == 0) {
                shim_wrap_cmd(&st, b, 0x10, tab[0][0], tab[0][1], 0, 0, 0);
            } else {
                shim_wrap_cmd(&st, b, 0x10, tab[idx][0], tab[idx][1], 1, 0, 0);
            }
            if (r) *r = st;
            if (st.code != 0) return r;
        }
    }
    return r;
}

/* ---- axis movement helpers (ported from LMCMIO MIO_MoveAxisTo / MIO_AxisGoOrigin) ----
   Both send one command and then poll GetState until (code==0 && !(v1 & 0x0040)),
   pumping the window message loop and cancelling on ESC/SPACE (ESC=0x1b, SPACE=0x20).
   CWnd-like object: HWND is stored at offset +0x20 (as in original LMCMIO).
   timeout_sec == 0 -> wait forever (MoveAxisTo); else return code 4 on timeout. */
static int axis_cancel_requested(void *wnd)
{
    MSG msg;
    HWND hwnd;
    if (!wnd) return 0;
    hwnd = *(HWND *)((unsigned char *)wnd + 0x20);
    if (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
        if ((msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) &&
            (msg.wParam == VK_ESCAPE || msg.wParam == VK_SPACE)) {
            return 1;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

static void axis_wait(unsigned char b, void *wnd, int timeout_sec, tagResult *r)
{
    tagResult st;
    DWORD start = GetTickCount();
    for (;;) {
        shim_getstate_raw(b, &st);
        if (st.code == 0 && (st.v1 & 0x0040) == 0) { *r = st; return; }
        if (axis_cancel_requested(wnd)) {
            tagResult rst;
            shim_reset_raw(b, &rst);
            r->code = 0x8c; r->v1 = st.v1; r->v2 = st.v2;
            return;
        }
        if (timeout_sec > 0) {
            DWORD elapsed = (GetTickCount() - start) / 1000u;
            if ((DWORD)timeout_sec < elapsed) {
                tagResult rst;
                shim_reset_raw(b, &rst);
                r->code = 4; r->v1 = st.v1; r->v2 = st.code;
                return;
            }
        }
        Sleep(0);
    }
}

tagResult * __cdecl shim_MIO_AxisGoOrigin(tagResult *r, unsigned char b, uint16_t a, int c, void *wnd)
{
    tagResult st;
    shim_log("MIO_AxisGoOrigin b=%u a=%04x timeout=%d\n", b, a, c);
    shim_wrap_cmd(&st, b, 0x28, a, 0, 0, 0, 0);
    if (r) *r = st;
    if (st.code != 0) return r;
    Sleep(1);
    axis_wait(b, wnd, c, r);
    return r;
}

tagResult * __cdecl shim_MIO_MoveAxisTo(tagResult *r, unsigned char b, uint16_t a, unsigned long dist, void *wnd)
{
    uint16_t blk[6];
    tagResult st;
    blk[0] = 0x29;
    blk[1] = (uint16_t)(dist & 0xffff);
    blk[2] = (uint16_t)((dist >> 16) & 0xffff);
    if (a != 0) blk[2] |= 0x4000;
    blk[3] = blk[4] = blk[5] = 0;
    shim_log("MIO_MoveAxisTo b=%u a=%04x dist=%08lx\n", b, a, dist);
    shim_cmd_raw(b, blk, &st);
    if (r) *r = st;
    if (st.code != 0) return r;
    Sleep(1);
    axis_wait(b, wnd, 0, r);
    return r;
}

/* NXP read with validation (LMCMIO FUN_10002ee0 with check=1):
   word0 = N in [2..0x3e], bytes at offset N and N+1 must be 0. */
static int nxp_read_valid(unsigned char b, unsigned char *rsp)
{
    unsigned int n;
    if (!shim_MIO_ReadNxp(b, rsp, 0x40)) return 0;
    n = (unsigned int)(rsp[0] | (rsp[1] << 8));
    if (n < 2 || n > 0x3e) return 0;
    if (rsp[n] != 0 || rsp[n + 1] != 0) return 0;
    return 1;
}

/* NXP string-select command (LMCMIO FUN_10002f40) */
static int nxp_send_string(unsigned char b, const char *s)
{
    unsigned char req[0x42];
    int L = (int)strlen(s);
    unsigned char rsp[0x40];
    if (L <= 0 || L >= 0x34) return 0;
    ZeroMemory(req, sizeof(req));
    req[0] = 0x08; req[1] = 0x00;
    req[2] = 0x00;
    req[3] = (unsigned char)((L + 8) & 0xff); req[4] = (unsigned char)((L + 8) >> 8);
    req[5] = 0x90; req[6] = 0x30;
    req[11] = (unsigned char)(L & 0xff); req[12] = (unsigned char)(L >> 8);
    memcpy(req + 13, s, (size_t)L);
    req[0x40] = (unsigned char)((L + 13) & 0xff); req[0x41] = (unsigned char)((L + 13) >> 8);
    if (!shim_MIO_WriteNxp(b, req, sizeof(req))) return 0;
    Sleep(50);
    return nxp_read_valid(b, rsp);
}

int __cdecl shim_MIO_EleExecute(unsigned char b, char *s, void *p1, unsigned long n1, void *p2, unsigned long n2, unsigned long *out)
{
    static char last_cmd[32] = { 0 };
    unsigned char req[0x42];
    unsigned char rsp[0x40];
    unsigned int len;
    shim_log("MIO_EleExecute b=%u str='%s' n1=%lu n2=%lu\n", b, s ? s : "(null)", n1, n2);
    if (!s) return 0;
    if (strlen(s) > 0x10) return 0;
    if (strcmp(s, last_cmd) != 0) {
        if (!nxp_send_string(b, s)) { shim_log("  nxp_send_string failed\n"); return 0; }
        strncpy(last_cmd, s, sizeof(last_cmd) - 1);
        last_cmd[sizeof(last_cmd) - 1] = 0;
    }
    /* FUN_10003000: send data block as NXP command 0x3a90, read reply */
    if (n1 > 0x33) return 0;
    ZeroMemory(req, sizeof(req));
    req[0] = 0x08; req[1] = 0x00;
    req[2] = 0x00;
    req[3] = (unsigned char)((n1 + 8) & 0xff); req[4] = (unsigned char)((n1 + 8) >> 8);
    req[5] = 0x90; req[6] = 0x3a;
    req[11] = (unsigned char)(n1 & 0xff); req[12] = (unsigned char)(n1 >> 8);
    if (p1 && n1) memcpy(req + 13, p1, (size_t)n1);
    req[0x40] = (unsigned char)((n1 + 13) & 0xff); req[0x41] = (unsigned char)((n1 + 13) >> 8);
    if (!shim_MIO_WriteNxp(b, req, sizeof(req))) { shim_log("  ele write failed\n"); return 0; }
    Sleep(100);
    ZeroMemory(rsp, sizeof(rsp));
    if (!nxp_read_valid(b, rsp)) { shim_log("  ele read invalid\n"); return 0; }
    if (n2 != 0 && p2) {
        len = (unsigned int)(rsp[0] | (rsp[1] << 8));
        if (len >= 2) len -= 2; else len = 0;
        if (len > n2) len = (unsigned int)n2;
        if (out) *out = len;
        if (len) memcpy(p2, rsp + 2, len);
        shim_log("  ele ok len=%u first=%02x %02x %02x %02x\n", len,
                 len > 0 ? ((unsigned char *)p2)[0] : 0, len > 1 ? ((unsigned char *)p2)[1] : 0,
                 len > 2 ? ((unsigned char *)p2)[2] : 0, len > 3 ? ((unsigned char *)p2)[3] : 0);
    }
    return 1;
}

/* ---- MIO_SetSysParam (export added in LMCMIO.dll 40960 / EzCad2 2.14.11).
   Randomized device self-check over the NXP channel; ported 1:1 from the newer
   LMCMIO.dll (MIO_SetSysParam, FUN_10002f60, FUN_10002e40, FUN_10001110). ---- */
static unsigned int sysparam_tick(void)
{
    return (unsigned int)(GetTickCount() % 0xffu);
}

/* FUN_10002f60: 0x3a90 block transfer with validation; on success rsp holds the
   payload shifted down by 2 bytes (rsp+2 moved to rsp) and *outn = min(word0-2, 0x40). */
static int nxp_block_xfer(unsigned char b, const unsigned char *p, unsigned int n,
                          unsigned char *rsp, unsigned int *outn)
{
    unsigned char req[0x42];
    unsigned int ln;
    if (n > 0x33) return 0;
    ZeroMemory(req, sizeof(req));
    req[0] = 0x08; req[1] = 0x00;
    req[2] = 0x00;
    req[3] = (unsigned char)((n + 8u) & 0xff); req[4] = (unsigned char)(((n + 8u) >> 8) & 0xff);
    req[5] = 0x90; req[6] = 0x3a;
    req[11] = (unsigned char)(n & 0xff); req[12] = (unsigned char)((n >> 8) & 0xff);
    if (n && p) memcpy(req + 13, p, n);
    req[0x40] = (unsigned char)((n + 0x0du) & 0xff); req[0x41] = (unsigned char)(((n + 0x0du) >> 8) & 0xff);
    if (!shim_MIO_WriteNxp(b, req, sizeof(req))) return 0;
    Sleep(100);
    ZeroMemory(rsp, 0x40);
    if (!nxp_read_valid(b, rsp)) return 0;
    ln = (unsigned int)(rsp[0] | (rsp[1] << 8));
    if (ln < 2) ln = 0; else ln -= 2;
    if (ln > 0x40) ln = 0x40;
    if (outn) *outn = ln;
    if (ln) memmove(rsp, rsp + 2, ln);
    return 1;
}

int __cdecl shim_MIO_SetSysParam(unsigned char b, unsigned char *p1, unsigned int n1,
                                 unsigned char *out, unsigned int outlen)
{
    unsigned int t, idx;
    int i, ok;
    unsigned char cc = 0;
    unsigned char req[0x42];
    unsigned char rsp[0x40];
    unsigned char buf[0x40];
    shim_log("MIO_SetSysParam b=%u n1=%u out=%p outlen=%u\n", b, n1, (void *)out, outlen);
    (void)p1;
    t = sysparam_tick();
    if (!out) return 0;
    if (outlen < 0x40) { out[0] = 1; return 0; }
    i = (int)(t % 0x13u);
    out[0] = 0;
    ZeroMemory(req, sizeof(req));
    req[0] = 0x08; req[1] = 0x00;
    req[2] = 0x00;
    if (i < 0x0e) {
        unsigned int word5;
        int idxfield;
        unsigned char b9;
        req[3] = 0x08; req[4] = 0x00;
        if (i < 0x0b) {
            word5 = 0x680u;
            idxfield = i;
            if (i == 3 || i == 9) b9 = 2;
            else if (i == 4 || i == 5 || i == 6) { b9 = 4; if (i == 6) idxfield = 4; }
            else if (i == 1 || i == 7) b9 = 8;
            else b9 = 1;
        } else {
            idxfield = i - 0x0b;
            word5 = 0x3c90u;
            b9 = 0x10;
        }
        req[5] = (unsigned char)(word5 & 0xff); req[6] = (unsigned char)((word5 >> 8) & 0xff);
        req[7] = (unsigned char)(idxfield & 0xff); req[8] = (unsigned char)((idxfield >> 8) & 0xff);
        req[11] = b9; req[12] = 0;
        req[0x40] = 0x0d; req[0x41] = 0;
        if (!shim_MIO_WriteNxp(b, req, sizeof(req))) { out[0] = 2; return 0; }
        Sleep(50);
        ZeroMemory(rsp, sizeof(rsp));
        if (!shim_MIO_ReadNxp(b, rsp, 0x40)) { out[0] = 4; return 0; }
        if (rsp[0] == 0x3e) cc = 1;
        else if (i < 0x0b) {
            if (i == 3 || i == 9) { if (rsp[0] != 0x04) cc = 1; }
            else if (i == 4 || i == 5 || i == 6) { if (rsp[0] != 0x06) cc = 1; }
            else if (i == 1 || i == 7) { if (rsp[0] != 0x0a) cc = 1; }
            else { if (rsp[0] != 0x03) cc = 1; }
        } else { if (rsp[0] != 0x09) cc = 1; }
    } else {
        unsigned int blen = 0, got = 0, k;
        req[3] = 0x0f; req[4] = 0x00;
        req[5] = 0x90; req[6] = 0x30;
        req[11] = 0x07; req[12] = 0x00;
        memcpy(req + 13, "jczMod1", 7);
        req[0x40] = 0x14; req[0x41] = 0x00;
        if (!shim_MIO_WriteNxp(b, req, sizeof(req))) { out[0] = 2; return 0; }
        Sleep(50);
        ZeroMemory(rsp, sizeof(rsp));
        if (!shim_MIO_ReadNxp(b, rsp, 0x40)) { out[0] = 4; return 0; }
        if (rsp[0] == 0x02) {
            ok = 0;
            ZeroMemory(buf, sizeof(buf));
            buf[0] = 0;
            if (i < 0x10) {
                blen = (i == 0x0e) ? 8u : 0x10u;
                buf[1] = (unsigned char)blen;
                for (k = 0; k < blen; k++) buf[k + 2] = (unsigned char)sysparam_tick();
                if (!nxp_block_xfer(0, buf, blen + 2, rsp, &got)) { out[0] = 5; return 0; }
                if (got < 2) cc = 1;
                else ok = (rsp[1] == (unsigned char)blen);
            } else if (i < 0x12) {
                blen = (i == 0x10) ? 0x24u : 0x0cu;
                buf[1] = (unsigned char)blen;
                for (k = 0; k < blen; k++) buf[k + 2] = (unsigned char)sysparam_tick();
                if (!nxp_block_xfer(0, buf, blen + 2, rsp, &got)) { out[0] = 5; return 0; }
                ok = (got == 2);
            } else {
                for (k = 0; k < 0x22u; k++) buf[k] = (unsigned char)sysparam_tick();
                if (buf[0] < 2) buf[0] = 8;
                if (!nxp_block_xfer(0, buf, 0x22u, rsp, &got)) { out[0] = 5; return 0; }
                ok = (got == 2);
            }
            if (cc == 0) cc = ok ? 0 : 1;
        } else {
            cc = 1;
        }
    }
    {
        unsigned int t2 = sysparam_tick();
        idx = t2 & 0x3fu;
        if (idx < 2) idx = 0x1f;
        out[1] = (unsigned char)idx;
        out[idx] = cc;
        for (unsigned int k = 2; k < idx; k++) out[k] = (unsigned char)(k + t2);
        for (unsigned int k = idx + 1; k < outlen; k++) out[k] = (unsigned char)(k + t2);
    }
    shim_log("  setsys i=%d cc=%u idx=%u ret=1\n", i, cc, idx);
    return 1;
}
