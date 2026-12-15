#include "shim.h"
#include <string.h>

void __cdecl shim_wrap_cmd(tagResult *r, unsigned char board, uint16_t cmd,
                           uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint16_t e);
void shim_log(const char *fmt, ...);

/* MSVC struct-return convention: callee must return hidden-pointer in EAX */
#define W1(name, cmd) \
tagResult * __cdecl shim_MIO_##name(tagResult *r, unsigned char b) { shim_log("MIO_" #name " b=%u\n", b); shim_wrap_cmd(r, b, cmd, 0, 0, 0, 0, 0); return r; }
#define W1V(name, cmd) \
tagResult * __cdecl shim_MIO_##name(tagResult *r, unsigned char b, uint16_t v) { shim_log("MIO_" #name " b=%u v=%04x\n", b, v); shim_wrap_cmd(r, b, cmd, v, 0, 0, 0, 0); return r; }

W1(DisableLaser, 2)
W1(EnableLaser, 4)
W1(ExecuteList, 5)
W1(GetSerialNo, 9)
W1(GetListStatus, 10)
W1(GetPositionXY, 0xc)
W1(LaserSignalOff, 0xe)
W1(LaserSignalOn, 0xf)
W1(ResetList, 0x12)
W1(RestartList, 0x13)
W1(SetEndOfList, 0x19)
W1(StopExecute, 0x1f)
W1(StopList, 0x20)
W1(ReadPort, 0x25)
W1(IPG_GetStMO_AP, 0x34)

W1V(SetControlMode, 0x16)
W1V(SetDelayMode, 0x17)
W1V(SetMaxPolyDelay, 0x18)
W1V(SetFirstPulseKiller, 0x1a)
W1V(SetPwmHalfPeriod, 0x1e)
W1V(SetPwmPulseWidth, 6)
W1V(WriteAnalogPort1, 0x22)

/* LMCMIO clamps/remaps: SetLaserMode(3|4 -> 1); SetTiming(0 -> 1, >255 -> 255) */
tagResult * __cdecl shim_MIO_SetLaserMode(tagResult *r, unsigned char b, uint16_t v)
{
    if (v == 3 || v == 4) v = 1;
    shim_wrap_cmd(r, b, 0x1b, v, 0, 0, 0, 0);
    return r;
}

tagResult * __cdecl shim_MIO_SetTiming(tagResult *r, unsigned char b, uint16_t v)
{
    if (v == 0) v = 1;
    else if (v > 0xff) v = 0xff;
    shim_wrap_cmd(r, b, 0x1c, v, 0, 0, 0, 0);
    return r;
}

tagResult * __cdecl shim_MIO_GetVersion(tagResult *r, unsigned char b, uint16_t v)
{ shim_wrap_cmd(r, b, 7, 1, 0, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_GotoXY(tagResult *r, unsigned char b, uint16_t x, uint16_t y)
{ shim_wrap_cmd(r, b, 0xd, x, y, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_WritePort(tagResult *r, unsigned char b, uint16_t a, uint16_t c)
{ shim_wrap_cmd(r, b, 0x21, a, c, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_WriteAnalogPort2(tagResult *r, unsigned char b, uint16_t v)
{ shim_wrap_cmd(r, b, 0x23, 0, v, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_WriteAnalogPortX(tagResult *r, unsigned char b, uint16_t a, uint16_t c)
{ shim_wrap_cmd(r, b, 0x24, a, c, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_SetAxisMotionParam(tagResult *r, unsigned char b, uint16_t a, uint16_t c)
{ shim_wrap_cmd(r, b, 0x26, a, c, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_SetAxisOriginParam(tagResult *r, unsigned char b, uint16_t a, uint16_t c)
{ shim_wrap_cmd(r, b, 0x27, a, c, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_GetAxisPos(tagResult *r, unsigned char b, uint16_t a)
{ shim_wrap_cmd(r, b, 0x2a, a, 0, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_SetFpkParam(tagResult *r, unsigned char b, uint16_t a, uint16_t c, uint16_t d, uint16_t e)
{ shim_wrap_cmd(r, b, 0x62, a, c, d, e, 0); return r; }

tagResult * __cdecl shim_MIO_SetFpkParam2(tagResult *r, unsigned char b, uint16_t a, uint16_t c, uint16_t d, uint16_t e)
{ shim_wrap_cmd(r, b, 0x2e, a, c, d, e, 0); return r; }

tagResult * __cdecl shim_MIO_IPG_OpenMO(tagResult *r, unsigned char b, int on)
{ shim_wrap_cmd(r, b, 0x33, on ? 1 : 0, 0, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_ENABLEZ(tagResult *r, unsigned char b, int on)
{ shim_wrap_cmd(r, b, on ? 0x39 : 0x3a, 0, 0, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_SetSPISimmerCurrent(tagResult *r, unsigned char b, uint16_t a, int on)
{ shim_wrap_cmd(r, b, 0x3c, a, on ? 1 : 0, 0, 0, 0); return r; }

tagResult * __cdecl shim_MIO_SetStandby(tagResult *r, unsigned char b, uint16_t a, uint16_t c, int on)
{ shim_wrap_cmd(r, b, 0x1d, a, c, on ? 1 : 0, 0, 0); return r; }

/* Original LMCMIO: <out> = 0; send cmd with p1=(out!=0); if result code==0 then
   <out> = (low16(v2) << 16) | v1  (uVar2<<16 | uVar1>>16 of the 6-byte result). */
tagResult * __cdecl shim_MIO_GetFlyWaitCount(tagResult *r, unsigned char b, int a, long *out)
{
    if (out) *out = 0;
    shim_wrap_cmd(r, b, 0x2b, out ? 1 : 0, 0, 0, 0, 0);
    if (r && r->code == 0 && out) *out = (long)(((uint32_t)r->v2 << 16) | r->v1);
    return r;
}

tagResult * __cdecl shim_MIO_GetMarkCount(tagResult *r, unsigned char b, int a, long *out)
{
    if (out) *out = 0;
    shim_wrap_cmd(r, b, 0x2d, out ? 1 : 0, 0, 0, 0, 0);
    if (r && r->code == 0 && out) *out = (long)(((uint32_t)r->v2 << 16) | r->v1);
    return r;
}

tagResult * __cdecl shim_MIO_SETZDATA(tagResult *r, unsigned char b, unsigned char x, unsigned char y, uint16_t z)
{
    tagResult st;
    shim_getstate_raw(b, &st);
    if (st.code == 0 && ((uint32_t)st.v1 & 0x0100u) != 0) {
        if (r) { r->code = 3; r->v1 = 0; r->v2 = 0; }
        return r;
    }
    shim_wrap_cmd(r, b, 0x3b, (uint16_t)(((uint16_t)y << 8) | x), z, 0, 0, 0);
    return r;
}

