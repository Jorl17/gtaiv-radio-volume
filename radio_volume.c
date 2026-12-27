/* AppRecipes.RadioVolume.asi: changes the volume of the car radio in GTA IV Complete Edition 1.2.0.59 with keys.
 *
 * Every frame, the game sets the volume of the sound category FRONTEND_RADIO, in dB. This is the radio heard inside
 * the car: songs, DJs and phone interference. We take over that one call and add our own amount to the volume. The
 * game's Music slider and its fades for dialogue and menus are part of the volume we receive, so they work as before.
 * The radio of other cars is a different category, and we leave it alone. */

#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Addresses relative to the start of GTAIV.exe, which Windows loads at a different address each time. */
#define RADIO_CODE 0x4C3824          /* mov ecx, [frontend radio category], followed by the call we take over */
#define RADIO_CALL 0x4C3835
#define FRONTEND_RADIO_POINTER 0xD62540
#define SET_CATEGORY_VOLUME 0x8D53A0 /* audCategory::SetVolume(float), thiscall */

#define SILENCE_DB -99.0f /* the game uses -100 dB for silence */
#define MIN_CHANGE_DB -12.0f
#define MAX_CHANGE_DB 12.0f
#define DEFAULT_CHANGE_DB 6.0f
#define STEP_DB 2.0f

typedef void(__thiscall *SetCategoryVolume)(void *category, float volume);

/* The function the call went to: the game's, or that of a mod that took over the call before us. */
static SetCategoryVolume g_set_volume;
static float g_change_db = DEFAULT_CHANGE_DB;
static int g_louder_key, g_quieter_key;
static char g_ini[MAX_PATH], g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    FILE *f = fopen(g_log, "a");
    if (!f) return;
    va_list args;
    va_start(args, format);
    vfprintf(f, format, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

static float clamp_change(float db) { return fmaxf(MIN_CHANGE_DB, fminf(MAX_CHANGE_DB, db)); }

static int game_has_focus(void) {
    DWORD process_id = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process_id);
    return process_id == GetCurrentProcessId();
}

static int is_down(int key) { return key > 0 && (GetAsyncKeyState(key) & 0x8000) != 0; }

static void check_keys(void) {
    static int louder_was_down, quieter_was_down;
    const int louder = is_down(g_louder_key) || is_down(VK_ADD);
    const int quieter = is_down(g_quieter_key) || is_down(VK_SUBTRACT);
    float step = 0.0f;
    if (louder && !louder_was_down) step += STEP_DB;
    if (quieter && !quieter_was_down) step -= STEP_DB;
    louder_was_down = louder;
    quieter_was_down = quieter;
    if (step == 0.0f || !game_has_focus()) return;

    const float changed = clamp_change(g_change_db + step);
    if (changed == g_change_db) return;
    g_change_db = changed;
    char text[16];
    snprintf(text, sizeof text, "%.1f", changed);
    if (!WritePrivateProfileStringA("RadioVolume", "ChangeDb", text, g_ini)) log_line("Could not save the volume.");
    log_line("Changed to %+.1f dB.", changed);
}

static void __fastcall set_radio_volume(void *category, void *unused, float volume) {
    (void)unused;
    check_keys();
    g_set_volume(category, volume > SILENCE_DB ? volume + g_change_db : volume);
}

/* Compare the code around the call with that of 1.2.0.59, except for the call's destination. */
static int is_known_game(const uint8_t *base) {
    static const uint8_t kBeforeCall[] = {
        0xF3, 0x0F, 0x11, 0x44, 0x24, 0x28, /* movss [esp+0x28], xmm0 */
        0xF3, 0x0F, 0x11, 0x04, 0x24,       /* movss [esp], xmm0 */
        0xE8,                               /* call */
    };
    const IMAGE_NT_HEADERS32 *headers = (const void *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    if (headers->OptionalHeader.SizeOfImage < FRONTEND_RADIO_POINTER + 4) return 0;
    const uint8_t *code = base + RADIO_CODE;
    const uint32_t pointer = (uint32_t)(uintptr_t)(base + FRONTEND_RADIO_POINTER);
    return code[0] == 0x8B && code[1] == 0x0D && memcmp(code + 2, &pointer, 4) == 0 &&
           memcmp(code + 6, kBeforeCall, sizeof kBeforeCall) == 0;
}

static int take_over_call(uint8_t *base) {
    uint8_t *call = base + RADIO_CALL;
    int32_t offset;
    DWORD old;
    memcpy(&offset, call + 1, 4);
    g_set_volume = (SetCategoryVolume)(call + 5 + offset);
    if ((uint8_t *)g_set_volume != base + SET_CATEGORY_VOLUME) log_line("Another mod has this call too. We pass it on.");
    if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    offset = (int32_t)((uint8_t *)set_radio_volume - (call + 5));
    memcpy(call + 1, &offset, 4);
    VirtualProtect(call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    return 1;
}

static void install(HINSTANCE self) {
    char path[MAX_PATH], text[32];
    GetModuleFileNameA(self, path, sizeof path);
    char *dot = strrchr(path, '.');
    if (dot) *dot = 0;
    snprintf(g_ini, sizeof g_ini, "%s.ini", path);
    snprintf(g_log, sizeof g_log, "%s.log", path);
    DeleteFileA(g_log);
    if (!GetPrivateProfileIntA("RadioVolume", "Enabled", 1, g_ini)) {
        log_line("Off in the ini.");
        return;
    }
    float change;
    GetPrivateProfileStringA("RadioVolume", "ChangeDb", "", text, sizeof text, g_ini);
    if (sscanf(text, "%f", &change) == 1 && isfinite(change)) g_change_db = clamp_change(change);
    g_louder_key = GetPrivateProfileIntA("RadioVolume", "LouderKey", VK_OEM_PLUS, g_ini);
    g_quieter_key = GetPrivateProfileIntA("RadioVolume", "QuieterKey", VK_OEM_MINUS, g_ini);

    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    if (!is_known_game(base)) log_line("Not GTA IV 1.2.0.59, or its radio code is changed. Nothing was patched.");
    else if (!take_over_call(base)) log_line("Windows did not allow the patch. Nothing was patched.");
    else log_line("On, at %+.1f dB.", g_change_db);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
