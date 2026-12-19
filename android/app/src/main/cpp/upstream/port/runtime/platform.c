/* Linux / Windows / macOS / Android differences: see platform.h */
#define _GNU_SOURCE   /* pthread_setname_np */
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __ANDROID__
#include <fcntl.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <malloc.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#endif

int platform_exe_dir(char *out, size_t n) {
#ifdef __ANDROID__
    /* no executable on disk (libmain.so inside the APK): the game folder is the
     * answer every caller wants; /proc/self/exe would point at the app_process
     * binary in /system/bin, which holds nothing of the game's */
    const char *d = getenv("SSTHEH_DATA_DIR");
    snprintf(out, n, "%s", d && *d ? d : CDZ_ANDROID_DIR);
    return 0;
#elif defined(_WIN32)
    char exe[1024];
    DWORD k = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!k || k >= sizeof exe) return -1;
    for (char *c = exe; *c; c++) if (*c == '\\') *c = '/';
#elif defined(__APPLE__)
    char path[PATH_MAX], exe[PATH_MAX];
    uint32_t k = sizeof path;
    if (_NSGetExecutablePath(path, &k) != 0 || !realpath(path, exe)) return -1;
#else
    char exe[1024];
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k <= 0) return -1;
    exe[k] = 0;
#endif
#ifndef __ANDROID__                    /* Android returned above: no exe path to trim */
    char *slash = strrchr(exe, '/');
    if (!slash) return -1;
    *slash = 0;
    snprintf(out, n, "%s", exe);
#endif
    return 0;
}

void platform_data_dir(char *out, size_t n) {
#ifdef __ANDROID__
    /* /sdcard/CDZHades itself: memcard1/, window, widescreen, training, textures/,
     * fonts/ and log.txt all land next to the CHD, where the user can see and send
     * them. Needs the same all-files/storage permission the launcher asks for to
     * read the CHD; without it mkdir/open fail and the log says so. */
    const char *d = getenv("SSTHEH_DATA_DIR");
    snprintf(out, n, "%s", d && *d ? d : CDZ_ANDROID_DIR);
    mkdir(out, 0755);
    return;
#else
    char base[1024];
#ifdef _WIN32
    const char *a = getenv("APPDATA");
    snprintf(base, sizeof base, "%s", a && *a ? a : ".");
    for (char *c = base; *c; c++) if (*c == '\\') *c = '/';
#else
    const char *d = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    if (d && *d) snprintf(base, sizeof base, "%s", d);
#ifdef __APPLE__
    else snprintf(base, sizeof base, "%s/Library/Application Support", h ? h : "/tmp");
#else
    else snprintf(base, sizeof base, "%s/.local/share", h ? h : "/tmp");
#endif
#endif
    mkdir(base, 0755);
    snprintf(out, n, "%s/sstheh", base);
    mkdir(out, 0755);
#endif
}

void platform_log_init(void) {
#ifdef __ANDROID__
    static int done;
    if (done) return;
    done = 1;
    const char *e = getenv("SSTHEH_LOG");
    if (e && !strcmp(e, "0")) return;
    char dir[1024], path[1100], prev[1100];
    platform_data_dir(dir, sizeof dir);
    if (e && *e) snprintf(path, sizeof path, "%s", e);
    else snprintf(path, sizeof path, "%s/log.txt", dir);
    /* keep one previous run: a crash loop must not erase the log that matters */
    snprintf(prev, sizeof prev, "%s/log-prev.txt", dir);
    if (!(e && *e)) rename(path, prev);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;                 /* no storage permission yet: logcat keeps stderr */
    fflush(stdout);
    fflush(stderr);
    dup2(fd, STDOUT_FILENO);
    dup2(fd, STDERR_FILENO);
    if (fd > STDERR_FILENO) close(fd);
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    fprintf(stderr, "[android] log file %s (previous run: log-prev.txt)\n", path);
    fprintf(stderr, "[android] game folder %s, video default NTSC 60 Hz "
                    "(SSTHEH_50HZ=1 is the PAL 50 Hz option, never the default)\n", dir);
#endif
}

void platform_cache_base(char *out, size_t n) {
#ifdef __ANDROID__
    char dir[1024];
    platform_data_dir(dir, sizeof dir);
    snprintf(out, n, "%s/cache", dir);
    return;
#else
    const char *d = getenv("XDG_CACHE_HOME"), *h = getenv("HOME");
    if (d && *d) snprintf(out, n, "%s", d);
#ifdef __APPLE__
    else snprintf(out, n, "%s/Library/Caches", h ? h : "/tmp");
#else
    else snprintf(out, n, "%s/.cache", h ? h : "/tmp");
#endif
#endif
}

void *platform_aligned_alloc(size_t align, size_t size) {
#ifdef _WIN32
    return _aligned_malloc(size, align);
#elif defined(__ANDROID__)
    /* aligned_alloc is API 28+ in bionic; posix_memalign is API 16+. Callers ask
     * for 64-byte alignment (EE RAM, GS event buffers) and free with free(), which
     * posix_memalign memory allows. Alignment must be a power of two and at least
     * sizeof(void *); size need not be a multiple of it (unlike aligned_alloc). */
    if (align < sizeof(void *)) align = sizeof(void *);
    void *p = NULL;
    if (posix_memalign(&p, align, size ? size : align) != 0) return NULL;
    return p;
#else
    return aligned_alloc(align, (size + align - 1) / align * align);
#endif
}

void platform_aligned_free(void *p) {
#ifdef _WIN32
    _aligned_free(p);
#else
    free(p);
#endif
}

int platform_match(const char *p, const char *s) {
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (p[1] == '*') p++;
            for (const char *t = s;; t++) {
                if (platform_match(p + 1, t)) return 1;
                if (!*t) return 0;
            }
        }
        if (!*s || (*p != '?' && *p != *s)) return 0;
    }
    return !*s;
}

double platform_cpu_seconds(void) {
#ifdef _WIN32
    FILETIME c, e, k, u;
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0;
    ULARGE_INTEGER a, b;
    a.LowPart = k.dwLowDateTime; a.HighPart = k.dwHighDateTime;
    b.LowPart = u.dwLowDateTime; b.HighPart = u.dwHighDateTime;
    return (double)(a.QuadPart + b.QuadPart) / 1e7;
#else
    struct timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
#endif
}

void platform_sleep_until(const struct timespec *when) {
#ifdef _WIN32
    static HANDLE timer;
    if (!timer) {
        timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        if (!timer) timer = CreateWaitableTimerW(NULL, TRUE, NULL);
    }
    for (;;) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long left = (long long)(when->tv_sec - now.tv_sec) * 1000000000LL + (when->tv_nsec - now.tv_nsec);
        if (left <= 0) return;
        if (left > 1500000 && timer) {                 /* the timer, then the last bit by yielding */
            LARGE_INTEGER due;
            due.QuadPart = -(left - 1000000) / 100;    /* relative, in 100 ns */
            if (SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE);
        } else SwitchToThread();
    }
#elif defined(__APPLE__)
    /* no absolute clock_nanosleep: sleep for what is left (nanosleep returns early on a signal, so again) */
    for (;;) {
        struct timespec now, left;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long ns = (long long)(when->tv_sec - now.tv_sec) * 1000000000LL + (when->tv_nsec - now.tv_nsec);
        if (ns <= 0) return;
        left.tv_sec = (time_t)(ns / 1000000000LL);
        left.tv_nsec = (long)(ns % 1000000000LL);
        if (nanosleep(&left, NULL) == 0) return;
        if (errno != EINTR) return;
    }
#else
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, when, NULL);
#endif
}

void platform_thread_name(pthread_t t, const char *name) {
#ifdef __APPLE__
    if (pthread_equal(t, pthread_self())) pthread_setname_np(name);
#else
    pthread_setname_np(t, name);
#endif
}

void platform_sleep_forever(void) {
#ifdef _WIN32
    for (;;) Sleep(INFINITE);
#else
    for (;;) pause();
#endif
}
