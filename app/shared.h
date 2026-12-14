/* SPDX-License-Identifier: MPL-2.0 */
/* One saved block for the FM-1 firmwares that keep little (ANTHEM, FLOOR): one store object, each firmware a section of
 * it. A firmware reads the whole block, changes only its own section and writes the whole block back, so what another
 * one saved there is kept. The block lives in the two sectors at 0xDE000 (app.h APP_STORE_MAP), which BLOOM leaves
 * alone: its saved projects, its bank and its reels are all elsewhere. (Bluetooth's pairings would sit there too, so these
 * firmwares are built without it.)
 * The same file in each firmware; a section starts with its owner's magic, and anything else there is "nothing saved". */
#pragma once
#define SH_BYTES 3072u                   /* the block: three sections of 1024 */
#define SH_ANTHEM 0u
#define SH_FLOOR 1024u                   /* (2048..3071: nobody's yet) */
static uint8_t sh_buf[SH_BYTES], sh_got;
static void sh_read(void)
{
    if (sh_got) return;
    if (plat_store_load(OBJ_SETTINGS, sh_buf, SH_BYTES) != (int)SH_BYTES) { uint32_t i; for (i = 0; i < SH_BYTES; i++) sh_buf[i] = 0; }
    sh_got = 1;
}
static void sh_get(uint32_t at, void *d, uint32_t n) { uint32_t i; sh_read(); for (i = 0; i < n; i++) ((uint8_t *)d)[i] = sh_buf[at + i]; }
static void sh_set(uint32_t at, const void *s, uint32_t n) { uint32_t i; sh_read(); for (i = 0; i < n; i++) sh_buf[at + i] = ((const uint8_t *)s)[i]; }
static int sh_commit(void) { sh_read(); return plat_store_save(OBJ_SETTINGS, sh_buf, SH_BYTES); }   /* 0: saved */
static void sh_again(void) { sh_got = 0; }                                                          /* (read it anew) */
