#ifndef LMC_SHIM_H
#define LMC_SHIM_H

#include <stdint.h>
#include <windows.h>

/* 6-byte result struct returned by most MIO_* functions:
   MSVC returns structs of size 6 via hidden pointer, layout = 3 x uint16 */
typedef struct tagResult {
    uint16_t code;
    uint16_t v1;
    uint16_t v2;
} tagResult;

typedef struct { HANDLE dev; void *winusb; int used; } board_t;

/* internal API (also used by miotest.exe) */
int  __cdecl shim_MIO_Open_impl(int flag);
int  __cdecl shim_MIO_OpenNewDev_impl(void);
void __cdecl shim_MIO_Close_impl(int board);
void __cdecl shim_MIO_CloseAll_impl(void);
void * __cdecl shim_MIO_GetDevHandle_impl(int board);
void __cdecl shim_get_class_guid(GUID *g);
int  __cdecl shim_cmd_raw(uint8_t board, const uint16_t blk[6], tagResult *r);
int  __cdecl shim_getstate_raw(uint8_t board, tagResult *r);
int  __cdecl shim_reset_raw(uint8_t board, tagResult *r);
int  __cdecl shim_writecmdbuf_raw(uint8_t board, const void *buf, tagResult *r);
int  __cdecl shim_transferdataz_raw(uint8_t board, const void *buf, uint32_t len, tagResult *r);
void __cdecl shim_info_map(uint16_t out[8]);
int  __cdecl shim_dbg_count(void);
int  __cdecl shim_dbg_last_error(void);

/* serialization (recursive critical section) around USB transactions */
void __cdecl shim_lock(void);
void __cdecl shim_unlock(void);

/* safety switch: set to 1 to enable EEPROM/NXP *modifying* APIs (unverified on hw) */
#ifndef LMC_ALLOW_EEPROM_WRITES
#define LMC_ALLOW_EEPROM_WRITES 0
#endif

/* build feature switch: include vendor firmware blob (firmware_blob.h) and loader upload.
   Build with -DLMC_WITH_FIRMWARE=0 to get a source-clean variant without vendor firmware data
   (loader-mode boards then require LightBurn/vendor driver once after a power cycle). */
#ifndef LMC_WITH_FIRMWARE
#define LMC_WITH_FIRMWARE 1
#endif

#endif
