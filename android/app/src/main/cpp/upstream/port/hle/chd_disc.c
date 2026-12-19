/* chd_disc.c -- see chd_disc.h. */
#include "chd_disc.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libchdr/chd.h>

#define SECTOR 2048u
/* Hunk cache: sequential streaming (CRI) hits the same hunk 8 sectors in a
 * row; a small LRU also absorbs directory/file re-reads. 8 hunks of the EU
 * disc = 8 * 19584 = ~153 KiB. */
#define CACHE_HUNKS 64u

struct cache_entry {
    uint32_t hunk;      /* UINT32_MAX = empty */
    uint64_t last_use;  /* LRU clock */
    uint8_t *data;      /* hunkbytes */
};

struct chd_disc {
    chd_file *chd;
    chd_disc_info info;
    pthread_mutex_t lock;
    struct cache_entry cache[CACHE_HUNKS];
    uint64_t clock;
    char error[160];
    char *path;             /* for reopen-with-fresh-state retry */
    uint32_t last_bad_hunk; /* hunk that already failed after a reopen */
    unsigned reopens;
};

static char open_error[160] = "no error";

static int fail(chd_disc *d, int code, const char *msg) {
    if (d) snprintf(d->error, sizeof d->error, "%s", msg);
    else snprintf(open_error, sizeof open_error, "%s", msg);
    return code;
}

int chd_disc_sniff(const char *path) {
    if (!path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t magic[8];
    size_t n = fread(magic, 1, sizeof magic, f);
    fclose(f);
    return n == sizeof magic && memcmp(magic, "MComprHD", 8) == 0;
}

/* Read one raw hunk through the cache. Caller holds d->lock.
 * Returns pointer to hunkbytes of decoded data, or NULL on error. */
static const uint8_t *get_hunk(chd_disc *d, uint32_t hunk) {
    struct cache_entry *victim = &d->cache[0];
    for (uint32_t i = 0; i < CACHE_HUNKS; i++) {
        if (d->cache[i].hunk == hunk) {
            d->cache[i].last_use = ++d->clock;
            return d->cache[i].data;
        }
        if (d->cache[i].last_use < victim->last_use) victim = &d->cache[i];
    }
    chd_error err = chd_read(d->chd, hunk, victim->data);
    if (err != CHDERR_NONE) {
        /* One retry with completely fresh codec state (new chd_file).
         * Hunk 185328 (sector 1482629, cdlz) decodes perfectly on the
         * host and failed deterministically on the device after
         * thousands of prior hunks through the same codec objects, so
         * state carried across hunks/codecs is a live suspect alongside
         * the arm64 codegen. A fresh handle distinguishes the two: if
         * the retry succeeds it was state; if it fails identically it
         * is the data/file copy, and last_bad_hunk stops reopen storms
         * for that hunk (a different failing hunk may reopen again). */
        if (hunk == d->last_bad_hunk || !d->path) {
            snprintf(d->error, sizeof d->error, "chd_read(hunk %u): %s", hunk,
                     chd_error_string(err));
            victim->hunk = UINT32_MAX;
            return NULL;
        }
        d->last_bad_hunk = hunk;
        fprintf(stderr, "[cdvd] chd_read hunk %u failed (%s); reopening CHD for fresh codec state (reopen #%u)\n",
                hunk, chd_error_string(err), d->reopens + 1);
        chd_file *fresh = NULL;
        chd_error oerr = chd_open(d->path, CHD_OPEN_READ, NULL, &fresh);
        if (oerr != CHDERR_NONE || !fresh) {
            snprintf(d->error, sizeof d->error,
                     "chd_read(hunk %u): %s; reopen failed: %s", hunk,
                     chd_error_string(err), chd_error_string(oerr));
            victim->hunk = UINT32_MAX;
            return NULL;
        }
        chd_close(d->chd);
        d->chd = fresh;
        d->reopens++;
        err = chd_read(d->chd, hunk, victim->data);
        if (err != CHDERR_NONE) {
            fprintf(stderr, "[cdvd] chd_read hunk %u still failing after reopen (%s): data/file problem, not codec state\n",
                    hunk, chd_error_string(err));
            snprintf(d->error, sizeof d->error,
                     "chd_read(hunk %u): %s (also after reopen)", hunk,
                     chd_error_string(err));
            victim->hunk = UINT32_MAX;
            return NULL;
        }
        fprintf(stderr, "[cdvd] chd_read hunk %u recovered after CHD reopen (was codec state)\n", hunk);
        snprintf(d->error, sizeof d->error,
                 "no error (hunk %u recovered after CHD reopen)", hunk);
        d->last_bad_hunk = UINT32_MAX;
    }
    victim->hunk = hunk;
    victim->last_use = ++d->clock;
    return victim->data;
}

/* Copy the 2048 user bytes of one sector out of its hunk. Caller holds lock. */
static int read_one_locked(chd_disc *d, uint32_t lsn, uint8_t *out) {
    uint32_t hunk = lsn / d->info.sectors_per_hunk;
    uint32_t in_hunk = lsn % d->info.sectors_per_hunk;
    const uint8_t *h = get_hunk(d, hunk);
    if (!h) return CHD_DISC_ERR_READ;
    memcpy(out, h + (size_t)in_hunk * d->info.unitbytes + d->info.data_offset, SECTOR);
    return CHD_DISC_OK;
}

int chd_disc_open(const char *path, chd_disc **out) {
    if (!path || !out) return CHD_DISC_ERR_ARG;
    *out = NULL;

    chd_file *chd = NULL;
    chd_error err = chd_open(path, CHD_OPEN_READ, NULL, &chd);
    if (err != CHDERR_NONE || !chd) {
        char buf[160];
        snprintf(buf, sizeof buf, "chd_open(%s): %s", path, chd_error_string(err));
        return fail(NULL, CHD_DISC_ERR_OPEN, buf);
    }

    const chd_header *hdr = chd_get_header(chd);
    chd_disc *d = calloc(1, sizeof *d);
    if (!d) { chd_close(chd); return fail(NULL, CHD_DISC_ERR_NOMEM, "calloc"); }
    d->chd = chd;
    pthread_mutex_init(&d->lock, NULL);
    snprintf(d->error, sizeof d->error, "no error");
    d->last_bad_hunk = UINT32_MAX;
    d->path = malloc(strlen(path) + 1);
    if (d->path) memcpy(d->path, path, strlen(path) + 1);

    d->info.version = hdr->version;
    memcpy(d->info.compressors, hdr->compression, sizeof d->info.compressors);
    d->info.hunkbytes = hdr->hunkbytes;
    d->info.unitbytes = hdr->unitbytes;
    d->info.logicalbytes = hdr->logicalbytes;

    /* Layouts we can serve as 2048-byte sectors. Anything else is rejected
     * loudly instead of being silently misread. */
    if (!((d->info.unitbytes == 2048) || (d->info.unitbytes == 2352) ||
          (d->info.unitbytes == 2448)) ||
        d->info.hunkbytes == 0 || d->info.hunkbytes % d->info.unitbytes != 0 ||
        d->info.logicalbytes % d->info.unitbytes != 0) {
        char buf[160];
        snprintf(buf, sizeof buf, "unsupported CHD layout: unit=%u hunk=%u logical=%llu",
                 d->info.unitbytes, d->info.hunkbytes,
                 (unsigned long long)d->info.logicalbytes);
        chd_disc_close(d);
        return fail(NULL, CHD_DISC_ERR_LAYOUT, buf);
    }
    d->info.sectors_per_hunk = d->info.hunkbytes / d->info.unitbytes;
    d->info.sector_count = d->info.logicalbytes / d->info.unitbytes;
    if (d->info.sector_count <= 16) {
        chd_disc_close(d);
        return fail(NULL, CHD_DISC_ERR_LAYOUT, "disc too small for an ISO9660 PVD");
    }

    for (uint32_t i = 0; i < CACHE_HUNKS; i++) {
        d->cache[i].hunk = UINT32_MAX;
        d->cache[i].data = malloc(d->info.hunkbytes);
        if (!d->cache[i].data) {
            chd_disc_close(d);
            return fail(NULL, CHD_DISC_ERR_NOMEM, "hunk cache malloc");
        }
    }

    /* Probe sector 16 for the PVD at each plausible user-data offset,
     * mirroring upstream find_layout(). Order matters only if two offsets
     * could both match, which "\1CD001" makes practically impossible;
     * 2048-unit images can only be offset 0. */
    static const uint32_t offsets[] = {0, 16, 24};
    uint32_t hunk16 = 16 / d->info.sectors_per_hunk;
    uint32_t in16 = 16 % d->info.sectors_per_hunk;
    pthread_mutex_lock(&d->lock);
    const uint8_t *h = get_hunk(d, hunk16);
    int found = 0;
    if (h) {
        const uint8_t *unit = h + (size_t)in16 * d->info.unitbytes;
        for (size_t i = 0; i < sizeof offsets / sizeof *offsets; i++) {
            if (offsets[i] + SECTOR <= d->info.unitbytes &&
                memcmp(unit + offsets[i], "\1CD001", 6) == 0) {
                d->info.data_offset = offsets[i];
                found = 1;
                break;
            }
        }
    }
    pthread_mutex_unlock(&d->lock);
    if (!h) {
        char buf[160];
        snprintf(buf, sizeof buf, "%s", d->error);
        chd_disc_close(d);
        return fail(NULL, CHD_DISC_ERR_READ, buf);
    }
    if (!found) {
        chd_disc_close(d);
        return fail(NULL, CHD_DISC_ERR_LAYOUT,
                    "no ISO9660 PVD (\\1CD001) at sector 16 at offset 0/16/24");
    }

    *out = d;
    return CHD_DISC_OK;
}

void chd_disc_close(chd_disc *d) {
    if (!d) return;
    for (uint32_t i = 0; i < CACHE_HUNKS; i++) free(d->cache[i].data);
    free(d->path);
    if (d->chd) chd_close(d->chd);
    pthread_mutex_destroy(&d->lock);
    free(d);
}

const chd_disc_info *chd_disc_get_info(const chd_disc *d) {
    return d ? &d->info : NULL;
}

const char *chd_disc_last_error(const chd_disc *d) {
    return d ? d->error : open_error;
}

int chd_disc_read_sectors(chd_disc *d, uint32_t lsn, uint32_t count, uint8_t *out) {
    if (!d || (!out && count)) return CHD_DISC_ERR_ARG;
    if (count == 0) return CHD_DISC_OK;
    if ((uint64_t)lsn + count > d->info.sector_count) {
        char buf[160];
        snprintf(buf, sizeof buf, "read [%u, +%u) past end (%llu sectors)", lsn, count,
                 (unsigned long long)d->info.sector_count);
        return fail(d, CHD_DISC_ERR_RANGE, buf);
    }
    pthread_mutex_lock(&d->lock);
    int rc = CHD_DISC_OK;
    for (uint32_t i = 0; i < count; i++) {
        rc = read_one_locked(d, lsn + i, out + (size_t)i * SECTOR);
        if (rc != CHD_DISC_OK) break;
    }
    pthread_mutex_unlock(&d->lock);
    return rc;
}
