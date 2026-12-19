/*
 * Which release of the game is running: the European (SLES-541.62) or the Japanese (SLPS-257.44).
 * Both are translated into this executable (generated/recomp, generated-jp/recomp: JP_F_... functions);
 * the executable loaded picks the translated code the CPU dispatches to (cpu.c) and the column of
 * game.h the native code reads its addresses from.
 *
 * Android is European-only (the disc the port targets): generated-jp/ is not linked,
 * the Japanese table symbols are weak so the link succeeds without them, and a
 * Japanese executable is refused with a log line instead of dispatching into code
 * that is not there.
 */
#include "game.h"
#include "runtime.h"

extern const FuncEntry eu_functab[];                       /* generated: address -> translated function */
extern const int eu_functab_count;
#ifdef __ANDROID__
extern const FuncEntry jp_functab[] __attribute__((weak)); /* generated-jp/ not linked on Android */
extern const int jp_functab_count __attribute__((weak));
#else
extern const FuncEntry jp_functab[];
extern const int jp_functab_count;
#endif
extern const FuncEntry *rt_functab;                         /* cpu.c: the one dispatched to */
extern int rt_functab_count;

static const u32 table[GAME_VERSIONS][GA_COUNT] = {
#define GAME_EU_VALUE(name, eu, jp) eu,
#define GAME_JP_VALUE(name, eu, jp) jp,
    {GAME_ADDRESSES(GAME_EU_VALUE)},
    {GAME_ADDRESSES(GAME_JP_VALUE)},
};

static const struct {
    u64 fnv;            /* FNV-1a of the whole executable */
    const char *name;
    GameVersion version; /* translated code / address column this build runs on */
} known[] = {
    {0x61BAC351F3463E34ull, "Saint Seiya: The Hades (Europe, SLES-54162)", GAME_EU},
    {0x1855DF702BBE6B8Dull, "Saint Seiya: Meiou Hades Juunikyuu-hen (Japan, SLPS-25744)", GAME_JP},
    /* Brazilian fan-dub build (professor's disc, ELF sha1
     * 888c06da023c9e90d2ab76a91d0735d2371996fc): byte-compared against the
     * European ELF it differs in exactly 14 bytes, all inside the BS\*.BSB /
     * CHARACTER\*.MPL filename tables (asset indices remapped for the dub) -
     * code and every address are identical, so it runs on the European
     * translated code and the ELF's own data tables pick the dubbed assets. */
    {0x65AA85FBD79619EAull, "Saint Seiya: The Hades (Brasil, dublagem de fas, SLES-54162)", GAME_EU},
};
#define KNOWN_COUNT (int)(sizeof known / sizeof known[0])

u32 game_addr[GA_COUNT];
GameVersion game_version = GAME_EU;
static const char *selected_name = "Saint Seiya: The Hades (Europe, SLES-54162)";

int game_select(const void *elf, u32 size) {
    u64 h = 0xCBF29CE484222325ull;
    for (u32 i = 0; i < size; i++) h = (h ^ ((const u8 *)elf)[i]) * 0x100000001B3ull;
    int k = -1;
    for (int i = 0; i < KNOWN_COUNT; i++)
        if (known[i].fnv == h) k = i;
    if (k < 0) return -1;
    int v = known[k].version;
#ifdef __ANDROID__
    if (v == GAME_JP) {                  /* generated-jp/ is not in the Android build */
        rt_log("main", "Japanese release (SLPS-257.44): this Android build is European-only "
                       "(SLES-541.62), refusing to start");
        return -1;
    }
#endif
    game_version = (GameVersion)v;
    for (int i = 0; i < GA_COUNT; i++) game_addr[i] = table[v][i];
    rt_functab = v == GAME_JP ? jp_functab : eu_functab;
    rt_functab_count = v == GAME_JP ? jp_functab_count : eu_functab_count;
    selected_name = known[k].name;
    rt_log("main", "%s", selected_name);
    return v;
}

const char *game_name(void) { return selected_name; }
