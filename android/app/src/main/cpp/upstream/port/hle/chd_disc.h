/*
 * chd_disc.h -- CHD disc adapter for the Saint Seiya: The Hades (EU) port.
 *
 * Purpose: let upstream port/hle/cdvd.c read a .chd directly instead of an
 * ISO, changing only cdvd_open()/read_sectors(). Everything above that point
 * (ISO9660 lookup, CRI/SRD sector reads, IOP modules) already speaks
 * "2048-byte sectors by LSN" and does not change.
 *
 * What a CHD unit looks like (proved on the professor's file, see README.md):
 * CHD v5, compressors cdlz/cdzl/cdfl, hunkbytes=19584, unitbytes=2448,
 * i.e. 8 units per hunk. A 2448-byte unit is a raw CD frame:
 * 2352-byte raw sector + 96-byte subcode. Inside the raw sector the
 * 2048 user bytes are NOT at offset 0 in general: Mode 1 raw puts them at
 * +16 (12 sync + 4 header), Mode 2 Form 1 at +24. Some dumps instead store
 * the 2048 bytes first and pad after. So this adapter does not hard-code
 * the offset: like upstream find_layout(), it probes sector 16 (the ISO9660
 * primary volume descriptor, "\1CD001") at each candidate offset and keeps
 * the one that matches. That makes it correct for 2048/2352/2448-unit CHDs
 * regardless of how the image was authored.
 *
 * Threading: chd_disc_read_sectors() is internally mutex-guarded, because
 * in cdvd.c both the EE side and the IOP modules read the disc.
 *
 * License of this adapter: same as the port (MIT). libchdr is BSD-3-Clause;
 * keep its LICENSE.txt with the vendored copy.
 */
#ifndef CHD_DISC_H
#define CHD_DISC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct chd_disc chd_disc;

typedef struct chd_disc_info {
    uint32_t version;          /* CHD format version (5 for the EU disc) */
    uint32_t compressors[4];   /* fourcc tags, e.g. 'cdlz','cdzl','cdfl',0 */
    uint32_t hunkbytes;        /* bytes per hunk (19584) */
    uint32_t unitbytes;        /* bytes per unit/sector frame (2448) */
    uint32_t sectors_per_hunk; /* hunkbytes / unitbytes (8) */
    uint32_t data_offset;      /* offset of the 2048 user bytes in a unit */
    uint64_t logicalbytes;     /* unitbytes * sector_count */
    uint64_t sector_count;     /* number of 2048-byte sectors exposed */
} chd_disc_info;

/* Return codes (0 = ok, negative = error). */
enum {
    CHD_DISC_OK = 0,
    CHD_DISC_ERR_OPEN = -1,    /* libchdr could not open / not a CHD */
    CHD_DISC_ERR_LAYOUT = -2,  /* unit size or PVD probe not recognised */
    CHD_DISC_ERR_RANGE = -3,   /* LSN/count outside the disc */
    CHD_DISC_ERR_READ = -4,    /* hunk decompression/read failed */
    CHD_DISC_ERR_NOMEM = -5,
    CHD_DISC_ERR_ARG = -6
};

/* Sniff the "MComprHD" magic without opening. 1 = CHD, 0 = not/unreadable.
 * cdvd_open() uses this to dispatch CHD vs the existing ISO path, so both
 * formats keep working from the same entry point. */
int chd_disc_sniff(const char *path);

/* Open and validate: header sanity + PVD probe at sector 16.
 * On success *out owns the handle; on failure *out is NULL. */
int chd_disc_open(const char *path, chd_disc **out);

void chd_disc_close(chd_disc *d);

const chd_disc_info *chd_disc_get_info(const chd_disc *d);

/* Human-readable detail for the last failure on this handle (or, when the
 * handle is NULL, for the last open failure on this thread's call path --
 * the string is static storage, copy it if you keep it). */
const char *chd_disc_last_error(const chd_disc *d);

/* Read `count` consecutive 2048-byte sectors starting at `lsn` into `out`
 * (count * 2048 bytes). Exact drop-in for cdvd.c's read_sectors().
 * count == 0 is a no-op success. Out-of-range is an error, never a
 * short/partial read: callers in cdvd.c treat any failure as SCECdErREAD. */
int chd_disc_read_sectors(chd_disc *d, uint32_t lsn, uint32_t count, uint8_t *out);

#ifdef __cplusplus
}
#endif
#endif /* CHD_DISC_H */
