/* Loads GTAIV.exe from disk as data at an arbitrary address, loads the plugin against that copy, and runs the game's
 * own radio volume code and category mixing code in it. The game is not started.
 *
 * Usage: test_radio_volume GTAIV.exe plugin.asi normal|off|unknown|chained */

#include <windows.h>
#include <winternl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CATEGORY_SIZE 0x70
#define RESULT_SIZE 0x24
enum { BASE, RADIO, CUTSCENE_FRONTEND, FRONTEND, SONGS, POSITIONED, COUNT };

static uint8_t *g_game;
static uint8_t g_categories[COUNT][CATEGORY_SIZE], g_results[COUNT][RESULT_SIZE];
static int g_failures, g_key, g_focused = 1, g_chained_calls;

static void check(const char *what, float got, float wanted) {
    const int ok = fabsf(got - wanted) < 0.01f;
    printf("%s %s: %.2f, expected %.2f\n", ok ? "ok  " : "FAIL", what, got, wanted);
    g_failures += !ok;
}

static void die(const char *what) { printf("FAIL %s (%lu)\n", what, GetLastError()); exit(2); }

static void load_game(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) die("open game");
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    rewind(f);
    uint8_t *file = malloc(size);
    if (fread(file, 1, size, f) != (size_t)size) die("read game");
    fclose(f);
    IMAGE_NT_HEADERS32 *nt = (void *)(file + ((IMAGE_DOS_HEADER *)file)->e_lfanew);
    g_game = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_game) die("allocate");
    memcpy(g_game, file, nt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        memcpy(g_game + s[i].VirtualAddress, file + s[i].PointerToRawData, min(s[i].SizeOfRawData, s[i].Misc.VirtualSize));
    const uint32_t delta = (uint32_t)(uintptr_t)g_game - nt->OptionalHeader.ImageBase;
    const IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (uint32_t at = 0; at < dir.Size;) {
        IMAGE_BASE_RELOCATION *block = (void *)(g_game + dir.VirtualAddress + at);
        if (!block->SizeOfBlock) break;
        uint16_t *entry = (uint16_t *)(block + 1);
        for (uint32_t i = 0; i < (block->SizeOfBlock - sizeof *block) / 2; i++)
            if (entry[i] >> 12 == IMAGE_REL_BASED_HIGHLOW)
                *(uint32_t *)(g_game + block->VirtualAddress + (entry[i] & 0xFFF)) += delta;
        at += block->SizeOfBlock;
    }
    free(file);
    printf("game loaded at %p instead of 0x400000\n", (void *)g_game);
}

static SHORT WINAPI fake_key_state(int key) { return key == g_key ? (SHORT)0x8000 : 0; }
static HWND WINAPI fake_foreground(void) { return NULL; }
static DWORD WINAPI fake_window_process(HWND window, DWORD *id) {
    (void)window;
    *id = g_focused ? GetCurrentProcessId() : 4;
    return 1;
}

static void replace_import(HMODULE module, const char *name, void *with) {
    uint8_t *base = (uint8_t *)module;
    IMAGE_NT_HEADERS32 *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d =
        (void *)(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA32 *names = (void *)(base + d->OriginalFirstThunk), *slots = (void *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, name) != 0) continue;
            DWORD old;
            VirtualProtect(slots, 4, PAGE_READWRITE, &old);
            slots->u1.Function = (DWORD)(uintptr_t)with;
            return;
        }
    }
    die(name);
}

static void __fastcall other_mod(void *category, void *unused, float volume) {
    (void)unused;
    g_chained_calls++;
    *(float *)((uint8_t *)category + 0x28) = volume;
}

/* Run the game's code from 0x8C3803 to 0x8C3879. It reads the fades from its stack frame: the inside radio's at 0x24,
 * the outside radio's at 0x34, both in the scale that the function at 0x890030 converts to dB, and the menu fade at
 * 0x20. The code ends in a jump back to us. */
__attribute__((used)) uint32_t g_saved_esp, g_stack[4096 + 64], g_entry, g_kept[4];
__attribute__((naked)) static void enter_game_code(void) {
    __asm__("pushal\n mov %esp, _g_saved_esp\n mov $0x11111111, %ebx\n mov $0x22222222, %esi\n mov $0x33333333, %edi\n"
            "mov $0x44444444, %ebp\n lea _g_stack+16384, %esp\n jmp *_g_entry\n");
}
__attribute__((naked)) static void leave_game_code(void) {
    __asm__("mov %ebx, _g_kept\n mov %esi, _g_kept+4\n mov %edi, _g_kept+8\n mov %ebp, _g_kept+12\n"
            "mov _g_saved_esp, %esp\n popal\n ret\n");
}

static void run_frame(float inside, float outside) {
    float *frame = (float *)&g_stack[4096];
    memset(frame, 0, 64 * 4);
    frame[0x24 / 4] = inside;
    frame[0x34 / 4] = outside;
    enter_game_code();
    if (g_kept[0] != 0x11111111 || g_kept[1] != 0x22222222 || g_kept[2] != 0x33333333 || g_kept[3] != 0x44444444) {
        printf("FAIL a register was not preserved\n");
        g_failures++;
    }
}

static float inside_db(void) { return *(float *)&g_categories[FRONTEND][0x28]; }
static float outside_db(void) { return *(float *)&g_categories[POSITIONED][0x28]; }

static void add_category(int id, int parent, float data_db) {
    uint8_t *c = g_categories[id];
    memset(c, 0, CATEGORY_SIZE);
    *(float *)(c + 4) = data_db;
    for (int o = 8; o <= 0x1C; o += 4) *(float *)(c + o) = 1.0f;
    for (int o = 0x2C; o <= 0x40; o += 4) *(float *)(c + o) = 1.0f;
    *(int16_t *)(c + 0x50) = (int16_t)parent;
    *(int16_t *)(c + 0x52) = (int16_t)id;
    memset(c + 0x54, 0xFF, 26);
    if (parent < 0) return;
    int16_t *children = (int16_t *)(g_categories[parent] + 0x54);
    while (*children != -1) children++;
    *children = (int16_t)id;
}

/* Run the game's own mixing of the category tree and return the resulting volume of one category. */
static float mixed_db(int id) {
    *(void **)(g_game + 0xD5F810) = g_categories;
    *(void **)(g_game + 0xD5F814) = g_results;
    ((void(__thiscall *)(void *, int))(g_game + 0x498280))(g_categories[BASE], 0);
    return *(float *)g_results[id];
}

static void press(int key) {
    g_key = key;
    for (int i = 0; i < 5; i++) run_frame(1.0f, 1.0f); /* the key stays down for several frames */
    g_key = 0;
    run_frame(1.0f, 1.0f);
}

int main(int argc, char **argv) {
    if (argc != 4) die("usage");
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *mode = argv[3];
    load_game(argv[1]);

    /* The levels are those of CATEGORIES.DAT15. */
    add_category(BASE, -1, -10.0f);
    add_category(RADIO, BASE, -5.0f);
    add_category(CUTSCENE_FRONTEND, RADIO, 0.0f);
    add_category(FRONTEND, CUTSCENE_FRONTEND, 5.0f);
    add_category(SONGS, FRONTEND, -3.0f);
    add_category(POSITIONED, RADIO, -12.0f);
    *(void **)(g_game + 0xD62540) = g_categories[FRONTEND];
    *(void **)(g_game + 0xD62544) = g_categories[POSITIONED];
    g_entry = (uint32_t)(uintptr_t)(g_game + 0x4C3803);
    uint8_t *end = g_game + 0x4C3879;
    end[0] = 0xE9;
    *(int32_t *)(end + 1) = (int32_t)((uint8_t *)leave_game_code - (end + 5));

    run_frame(1.0f, 1.0f);
    const float inside_before = inside_db(), outside_before = outside_db(), songs_before = mixed_db(SONGS);
    run_frame(0.25f, 1.0f);
    const float faded_before = inside_db();
    run_frame(0.0f, 1.0f);
    const float silent_before = inside_db();
    printf("without the plugin: inside %.2f, faded %.2f, silent %.2f, outside %.2f, songs in the mix %.2f dB\n",
           inside_before, faded_before, silent_before, outside_before, songs_before);

    uint8_t *call = g_game + 0x4C3835;
    if (!strcmp(mode, "unknown")) call[-1] ^= 1;
    if (!strcmp(mode, "chained")) *(int32_t *)(call + 1) = (int32_t)((uint8_t *)other_mod - (call + 5));
    uint8_t before[64];
    memcpy(before, call - 32, sizeof before);

    /* GetModuleHandle(NULL) returns this field, so the plugin finds the copy of the game. */
    void **image_base = (void **)((uint8_t *)NtCurrentTeb()->ProcessEnvironmentBlock + 8);
    void *own_base = *image_base;
    *image_base = g_game;
    HMODULE plugin = LoadLibraryA(argv[2]);
    *image_base = own_base;
    if (!plugin) die("load plugin");

    if (!strcmp(mode, "off") || !strcmp(mode, "unknown")) {
        const int same = memcmp(before, call - 32, sizeof before) == 0;
        printf("%s the game's code is untouched\n", same ? "ok  " : "FAIL");
        return !same;
    }
    int differing = 0;
    for (int i = 0; i < 64; i++) differing += before[i] != (call - 32)[i] && (i < 33 || i > 36);
    printf("%s only the call's destination changed\n", differing ? "FAIL" : "ok  ");
    g_failures += differing != 0;

    replace_import(plugin, "GetAsyncKeyState", (void *)fake_key_state);
    replace_import(plugin, "GetForegroundWindow", (void *)fake_foreground);
    replace_import(plugin, "GetWindowThreadProcessId", (void *)fake_window_process);

    run_frame(1.0f, 1.0f);
    check("inside radio at +6", inside_db(), inside_before + 6);
    check("outside radio unchanged", outside_db(), outside_before);
    check("songs in the game's mix", mixed_db(SONGS), songs_before + 6);
    for (int i = 0; i < 100000; i++) run_frame(1.0f, 1.0f);
    check("after 100000 frames", inside_db(), inside_before + 6);
    run_frame(0.25f, 1.0f);
    check("fade kept", inside_db(), faded_before + 6);
    run_frame(0.0f, 1.0f);
    check("silence stays silent", inside_db(), silent_before);
    press(VK_OEM_PLUS);
    check("+ held for five frames is one step", inside_db(), inside_before + 8);
    press(VK_ADD);
    check("number pad +", inside_db(), inside_before + 10);
    for (int i = 0; i < 5; i++) press(VK_OEM_PLUS);
    check("maximum", inside_db(), inside_before + 12);
    for (int i = 0; i < 20; i++) press(VK_SUBTRACT);
    check("minimum", inside_db(), inside_before - 12);
    for (int i = 0; i < 8; i++) press(VK_OEM_PLUS);
    press(VK_OEM_MINUS);
    check("back up, then -", inside_db(), inside_before + 2);
    g_focused = 0;
    press(VK_OEM_PLUS);
    check("keys ignored while another window is in front", inside_db(), inside_before + 2);
    if (!strcmp(mode, "chained")) {
        printf("%s the other mod's function still runs\n", g_chained_calls > 100000 ? "ok  " : "FAIL");
        g_failures += g_chained_calls <= 100000;
    }
    printf("%d failures\n", g_failures);
    return g_failures != 0;
}
