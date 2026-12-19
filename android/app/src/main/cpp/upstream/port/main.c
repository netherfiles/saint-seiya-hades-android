/*
 * Saint Seiya: The Hades, native: entry point.
 *
 *     sstheh [SLES_541.62 | SLPS_257.44] [--iso game.iso] [-q | -v]
 *     sstheh --compile-vu     compile the VU1 programs ahead of time, then exit
 *     sstheh --gs-replay file [warm]   replay a recording of the GS thread's work (port/gs/gsrec.c)
 *
 * Loads the executable's data into guest RAM (the code itself is the recompiled C linked into this
 * program: the European release's and the Japanese one's, picked by the executable, port/hle/game.c)
 * and starts the main thread at the ELF entry point.
 *
 * Android (frente 3): SDLActivity loads libmain.so and calls SDL_main() below; there are
 * no command-line arguments in practice, so everything is found in /sdcard/CDZHades/:
 * the first *.chd there is the disc (SSTHEH_DISC=<path> or --iso picks another; a plain
 * game.iso is the fallback), the boot executable SLES_541.62 is extracted from the disc
 * image itself into that folder (the user only supplies the CHD), the memory card and
 * settings live there too (platform_data_dir), and stdout/stderr go to log.txt there
 * (platform_log_init). The build is European-only: a Japanese disc is refused with a
 * log line instead of needing generated-jp/ linked in (port/hle/game.c).
 */
#define _GNU_SOURCE   /* pthread_setname_np */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <ctype.h>
#include <dirent.h>
#endif

#include "r5900.h"
#include "runtime.h"
#include "kernel.h"
#include "platform.h"
#include "../hle/game.h"

int cdvd_open(const char *path);
int cdvd_find(const char *path, u32 *lsn, u32 *size);
int cdvd_read(u32 lsn, u32 count, u8 *out);
int display_window(void);
void prof_start(void);
void perf_calibrate(void);
int display_shots(const int *at, int n);
void display_set_presses(const char *spec);
int vu_jit_ahead(int wait, int *queued);
int gsrec_replay(const char *path, int warm);

static u32 entry;

/* The executable the disc boots (SYSTEM.CNF: BOOT2 = cdrom0:\NAME;1), for disc/NAME: with both releases'
 * executables in disc/, the one of the image opened. NULL when it can't be read. */
static const char *boot_name(void) {
    static char name[32];
    u32 lsn, size;
    u8 buf[2048];
    if (!cdvd_find("\\SYSTEM.CNF;1", &lsn, &size) || cdvd_read(lsn, 1, buf)) return NULL;
    buf[size < sizeof buf ? size : sizeof buf - 1] = 0;
    const char *p = strstr((const char *)buf, "cdrom0:\\");
    if (!p) return NULL;
    p += 8;
    int n = 0;
    while (p[n] && p[n] != ';' && p[n] != '\r' && p[n] != '\n' && n < (int)sizeof name - 1) { name[n] = p[n]; n++; }
    name[n] = 0;
    return n ? name : NULL;
}

/* which release the executable is (port/hle/game.c): 0, or 1 when it is none the port was made from */
static int select_release(const char *elf) {
    FILE *f = fopen(elf, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(n > 0 ? (size_t)n : 1);
    int ok = n > 0 && fread(b, 1, (size_t)n, f) == (size_t)n && game_select(b, (u32)n) >= 0;
    free(b);
    fclose(f);
    if (!ok) fprintf(stderr, "%s is not an executable this port was made from: the European (SLES_541.62), "
                             "the Brazilian fan-dub, or the Japanese (SLPS_257.44) release\n", elf);
    return !ok;
}

static void *game_main(void *arg) {
    (void)arg;
    kernel_init();
    kernel_run(entry);
    return NULL;
}

/* disc/<name> where the game is: the folder it is run from, else next to the executable (a release:
 * the setup puts disc/ there), else one folder up (build/sstheh in the repository), else in the
 * settings folder (~/.local/share/sstheh/disc: the AppImage, which can't hold it) */
static const char *disc_file(const char *name) {
    static char paths[2][1100];
    static int k;
    char *out = paths[k++ & 1];
#ifdef __ANDROID__
    char dir[1024];
    platform_data_dir(dir, sizeof dir);          /* /sdcard/CDZHades */
    snprintf(out, 1100, "%s/%s", dir, name);
    return out;
#else
    char exe[1024];
    snprintf(out, 1100, "disc/%s", name);
    if (access(out, R_OK) == 0) return out;
    if (platform_exe_dir(exe, sizeof exe)) return out;
    snprintf(out, 1100, "%s/disc/%s", exe, name);
    if (access(out, R_OK) == 0) return out;
    snprintf(out, 1100, "%s/../disc/%s", exe, name);
    if (access(out, R_OK) == 0) return out;
    platform_data_dir(exe, sizeof exe);
    snprintf(out, 1100, "%s/disc/%s", exe, name);
    if (access(out, R_OK) == 0) return out;
    snprintf(out, 1100, "disc/%s", name);
    return out;
#endif
}

#ifdef __ANDROID__
/* The disc in /sdcard/CDZHades: SSTHEH_DISC if set, else the first *.chd in the folder
 * (alphabetical, so the choice is stable and logged), else game.iso as a fallback for
 * testing. The CHD itself is opened by cdvd_open (frente 1: libchdr behind cdvd.c);
 * this only picks the path. */
static const char *android_disc(void) {
    static char path[1100];
    const char *e = getenv("SSTHEH_DISC");
    if (e && *e) { snprintf(path, sizeof path, "%s", e); return path; }
    char dir[1024], best[256] = "";
    platform_data_dir(dir, sizeof dir);
    DIR *d = opendir(dir);
    if (d) {
        for (struct dirent *de; (de = readdir(d));) {
            size_t n = strlen(de->d_name);
            if (n < 5 || de->d_name[0] == '.') continue;
            const char *ext = de->d_name + n - 4;
            if (tolower((unsigned char)ext[1]) == 'c' && tolower((unsigned char)ext[2]) == 'h' &&
                tolower((unsigned char)ext[3]) == 'd' && ext[0] == '.' &&
                (!best[0] || strcmp(de->d_name, best) < 0))
                snprintf(best, sizeof best, "%s", de->d_name);
        }
        closedir(d);
    }
    if (best[0]) snprintf(path, sizeof path, "%s/%s", dir, best);
    else snprintf(path, sizeof path, "%s/game.iso", dir);
    return path;
}

/* The user supplies only the CHD, but the port loads the boot executable as a file.
 * Extract it from the opened disc image (SYSTEM.CNF's BOOT2 name) into the game
 * folder, fresh every boot (4 MB: cheap, and it can never be a stale/wrong ELF).
 * 0: extracted (or already there and extraction was impossible). */
static int android_extract_elf(const char *name, const char *out_path) {
    char guest[64];
    snprintf(guest, sizeof guest, "\\%s;1", name);
    u32 lsn, size;
    if (!cdvd_find(guest, &lsn, &size) || !size) {
        rt_log("main", "%s not found on the disc image", guest);
        return access(out_path, R_OK) == 0 ? 0 : -1;
    }
    FILE *f = fopen(out_path, "wb");
    if (!f) { rt_log("main", "cannot write %s (storage permission?)", out_path); return -1; }
    u8 buf[2048 * 16];
    u32 done = 0;
    int ok = 1;
    while (done < size && ok) {
        u32 chunk = size - done > sizeof buf ? (u32)sizeof buf : size - done;
        u32 sectors = (chunk + 2047) / 2048;
        if (cdvd_read(lsn + done / 2048, sectors, buf)) ok = 0;
        else if (fwrite(buf, 1, chunk, f) != chunk) ok = 0;
        done += chunk;
    }
    if (fclose(f) != 0) ok = 0;
    if (ok) rt_log("main", "extracted %s (%u bytes) from the disc image to %s", name, size, out_path);
    else rt_log("main", "extracting %s to %s failed", name, out_path);
    return ok ? 0 : -1;
}
#endif /* __ANDROID__ */

#ifdef __ANDROID__
static void android_read_options(void){
    char dir[1024], path[1100], line[512];
    platform_data_dir(dir,sizeof dir);
    snprintf(path,sizeof path,"%s/cdz-options.txt",dir);
    FILE *f=fopen(path,"r"); if(!f) return;
    while(fgets(line,sizeof line,f)){
        char *eq=strchr(line,'='); if(!eq) continue; *eq=0;
        char *v=eq+1; v[strcspn(v,"\r\n")]=0;
        if(!strcmp(line,"scale")) setenv("SSTHEH_SCALE",v,1);
        else if(!strcmp(line,"fps_limit")) setenv("SSTHEH_FPS_LIMIT",v,1);
        else if(!strcmp(line,"tex_cap")) setenv("SSTHEH_TEX_CAP",v,1);
        else if(!strcmp(line,"game_path") && *v && access(v,R_OK)==0) setenv("SSTHEH_DISC",v,1);
    }
    fclose(f);
    fprintf(stderr,"[android] options scale=%s fps_limit=%s tex_cap=%s\n",
        getenv("SSTHEH_SCALE")?getenv("SSTHEH_SCALE"):"2",
        getenv("SSTHEH_FPS_LIMIT")?getenv("SSTHEH_FPS_LIMIT"):"60",
        getenv("SSTHEH_TEX_CAP")?getenv("SSTHEH_TEX_CAP"):"0");
}
#endif
static int sstheh_main(int argc, char **argv) {
#ifdef __ANDROID__
    platform_log_init();
    android_read_options();
    const char *elf = NULL, *iso = android_disc();
#else
    const char *elf = NULL, *iso = disc_file("game.iso");
#endif
    int shots[64], nshots = 0, compile_vu = 0, warm = 30;
    const char *replay = NULL;
    const char *gen_vu = NULL;          /* the build: the game's VU1 programs written as C (port/gs/vu_jit.c) */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-q")) rt_verbose = 0;
        else if (!strcmp(argv[i], "-v")) rt_verbose = 2;
        else if (!strcmp(argv[i], "-vv")) rt_verbose = 3;
        else if (!strcmp(argv[i], "--trace")) rt_trace_on = 1;
        else if (!strcmp(argv[i], "--press") && i + 1 < argc) display_set_presses(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) {
            /* --shot 100,200,300: save the picture at those vertical blanks, no window */
            for (char *p = argv[++i]; *p && nshots < 64; p++) {
                shots[nshots++] = (int)strtol(p, &p, 10);
                if (!*p) break;
            }
        }
        else if (!strcmp(argv[i], "--iso") && i + 1 < argc) iso = argv[++i];
        else if (!strcmp(argv[i], "--compile-vu")) compile_vu = 1;
        else if (!strcmp(argv[i], "--gen-vu") && i + 1 < argc) gen_vu = argv[++i];
        else if (!strcmp(argv[i], "--gs-replay") && i + 1 < argc) {
            replay = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') warm = atoi(argv[++i]);
        }
        else elf = argv[i];
    }
    if (gen_vu && !elf) elf = disc_file("SLES_541.62");
    if (gen_vu) {                       /* only the executable is needed */
        int vu_jit_generate(const char *dir);
        memory_init();
        if (memory_load_elf(elf, &entry)) { fprintf(stderr, "cannot load %s\n", elf); return 1; }
        if (select_release(elf)) return 1;
        return vu_jit_generate(gen_vu);
    }
    if (cdvd_open(iso)) {
#ifdef __ANDROID__
        fprintf(stderr, "cannot open the disc image %s: put the game's .chd in /sdcard/CDZHades/ "
                        "(and allow file access), or set SSTHEH_DISC\n", iso);
#else
        fprintf(stderr, "cannot open the disc image %s (use --iso <file>)\n", iso);
#endif
        return 1;
    }
    rt_log("main", "disc image %s", iso);
    if (!elf) {                         /* the executable the disc boots: disc/SLES_541.62 or disc/SLPS_257.44 */
        const char *b = boot_name();
        elf = disc_file(b ? b : "SLES_541.62");
#ifdef __ANDROID__
        /* CHD-only on the phone: pull the boot ELF out of the image (see above).
         * b is a static buffer boot_name() owns; copy it before disc_file reuses
         * its own rotating buffers. */
        char boot[32];
        snprintf(boot, sizeof boot, "%s", b ? b : "SLES_541.62");
        if (android_extract_elf(boot, elf)) return 1;
#endif
    }
    memory_init();
    if (memory_load_elf(elf, &entry)) {
        fprintf(stderr, "cannot load %s\n", elf);
        return 1;
    }
    if (select_release(elf)) return 1;
    rt_log("main", "loaded %s, entry %08X", elf, entry);
    {
        /* the VU1 programs not compiled yet are compiled in the background from the start */
        int queued, n = vu_jit_ahead(compile_vu, &queued);
        if (compile_vu) {
            printf("%d VU1 programs, %d compiled now\n", n, queued);
            return n ? 0 : 1;
        }
    }
    perf_calibrate();
    if (replay) return gsrec_replay(replay, warm);
    prof_start();
    {
        extern int gpu_on;
        const char *r = getenv("SSTHEH_GS");
        gpu_on = !(r && !strcmp(r, "sw"));
    }
    /* the game runs on host threads of its own; this thread shows the picture */
    pthread_t game;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 64 << 20);
    pthread_create(&game, &a, game_main, NULL);
    platform_thread_name(game, "game");
    if (nshots) return display_shots(shots, nshots);
    return display_window();
}

/* Desktop entry point. On Android SDL3's SDLActivity loads libmain.so and calls
 * SDL_main; SDL_main.h is deliberately not included here (it macro-renames main),
 * the symbol is exported directly and both entries run the same code. The Android
 * library must therefore be built as libmain.so (the SDL convention). */
int main(int argc, char **argv) { return sstheh_main(argc, argv); }
#ifdef __ANDROID__
int SDL_main(int argc, char **argv) { return sstheh_main(argc, argv); }
#endif
