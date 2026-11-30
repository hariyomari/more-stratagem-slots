/* An offline host for HellForge code mods: a fake HfApi, fake Win32 input and time, and an overlay that records what a
 * screen draws. It prints a transcript of what the mod did, the same bytes for the same DLL and scenario, so two builds
 * of a mod can be compared without the game (tests/run.sh).
 *
 *     host.exe <scenario file> <work folder> <dll> [<dll> ...]
 *
 * A hellforge-mod.json beside a DLL gives its id and its folder's name (the id's last part) under <work>\mods.
 * %LOCALAPPDATA% is <work>\Local. Paths in a scenario are relative to the work folder.
 *
 * Scenario commands, one per line (# starts a comment line):
 *   write <path> [lf]          the lines up to a line END go into the file (CRLF line ends unless lf)
 *   delete <path>
 *   file <path>                prints the file with its line ends visible, or "missing"
 *   ls <folder>
 *   load <n>                   loads the n-th DLL and calls hellforge_mod_init
 *   unload <n>                 calls hellforge_mod_unload and revokes what the mod registered (the DLL stays loaded)
 *   drop <n>                   revokes what the mod registered without calling hellforge_mod_unload
 *   restart                    frees every DLL and forgets what they registered: load then starts them as a new game
 *                              (the named file mappings the mods made are let go, as when a process ends)
 *   game on|off                whether module_base("game.dll") and code_matches answer
 *   event <name>               game_loaded, network_ready, entities_ready, projectiles_ready, mods_changed, session_end
 *   state <name or number>     none, splash, title, ship, mission, prepare_ship, prepare_mission
 *   session solo|host|joiner [version] [host name]
 *   share <key hex> [bytes hex]   the shared table's row (no bytes: removed)
 *   share_refuse on|off        share_set answers 1
 *   tick [n]                   every game-thread callback, n times
 *   time +<ms>                 the clock GetTickCount64 reads
 *   key down|up <key>          what GetAsyncKeyState reads
 *   tap <key> ...              the keys held for one tick, then let go for another
 *   focus on|off               whether the game's window is in front
 *   mouse <x> <y>, press [left|right|middle], release [...], wheel <notches>, keys <key> ...
 *                              the next frame's HfInput, as the window's messages would make it
 *   frame [n]                  draws every open screen n times, 1920 x 1080, dt 1/60
 *   click <x> <y>              mouse, press, frame, release, frame
 *   quiet on|off               draw lines are not printed
 * A key is a letter or a digit (its key), a name (ctrl, shift, alt, esc, plus, minus, add, f5...), a decimal code of
 * two digits or more, or 0x and a hex code. */
#define HF_MOD_LOADER
#include <windows.h>
#include <shellapi.h>
#include <fcntl.h>
#include <io.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hellforge_mod.h"

#define MAX_MODS 8
#define MAX_CALLBACKS 64
#define MAX_SCREENS 64
#define MAX_ROWS 64
#define GAME_SIZE (64u << 20)
#define PATH_BYTES 1024

struct HfMod
{
    const HfApi* api; /* first: HF_API(mod) reads it from here */
    int index;        /* from 1, as on the command line */
    HMODULE dll;
    int loaded, gone;
    char dll_path[PATH_BYTES], folder[PATH_BYTES], id[128], name[128], last_log[2048];
};

static HfMod g_mods[MAX_MODS];
static int g_mod_count;
static HfMod* g_calling; /* the mod the host is calling into: module_base and code_matches don't say who asks */
static HfApi g_api;
static char g_work[PATH_BYTES];

static uint8_t g_keys[256];
static uint64_t g_clock = 1000000; /* not 0: mods use 0 for "never" */
static int g_focus = 1;
static int g_game_on;
static uint8_t* g_game;
static uint32_t g_state;
static HfSession g_session;
static int g_share_refuse;
static struct { uint64_t key; uint8_t value[64]; uint32_t bytes; } g_rows[MAX_ROWS];
static int g_row_count;

static struct { HfMod* mod; HfEvent event; HfEventCallback call; void* user; } g_event_calls[MAX_CALLBACKS];
static int g_event_count;
static int g_fired[8];
static struct { HfMod* mod; HfTickCallback call; void* user; } g_ticks[MAX_CALLBACKS];
static int g_tick_count;

/* As HellForge's overlay host has them (native/overlay/host.cpp). */
enum { CLOSED, OPENING, OPEN, CLOSING };
static struct Screen { HfMod* mod; HfScreen def; char name[64]; int state; } g_screens[MAX_SCREENS];
static int g_screen_count;
static int g_captured;
static struct { float x, y, wheel; uint32_t down, pressed, released, keys[16], key_count; } g_pending;
static int g_quiet;
static uint32_t g_frame;
static uint32_t g_images;

#define MAX_MAPPINGS 32
static HANDLE g_mappings[MAX_MAPPINGS];
static void* g_views[MAX_MAPPINGS];
static int g_mapping_count, g_view_count;

/* ---- the transcript ---------------------------------------------------------------------------------------------- */

/* One line, with the work folder's path (it differs between runs) written as <work>. */
static void Line(const char* text)
{
    size_t work = strlen(g_work);
    for (const char* p = text; *p;)
    {
        if (work != 0 && _strnicmp(p, g_work, work) == 0)
        {
            fputs("<work>", stdout);
            p += work;
        }
        else fputc(*p++, stdout);
    }
    fputc('\n', stdout);
    fflush(stdout); /* a crash in the mod must not lose what came before it */
}

static void OutV(HfMod* mod, const char* format, va_list arguments)
{
    char text[8192];
    int n = 0;
    if (mod != NULL && g_mod_count > 1) n = snprintf(text, sizeof text, "[%d] ", mod->index);
    vsnprintf(text + n, sizeof text - (size_t)n, format, arguments);
    Line(text);
}

static void Out(HfMod* mod, const char* format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    OutV(mod, format, arguments);
    va_end(arguments);
}

static void DrawOut(const char* format, ...)
{
    if (g_quiet) return;
    va_list arguments;
    va_start(arguments, format);
    OutV(g_calling, format, arguments);
    va_end(arguments);
}

static void Fail(const char* format, ...)
{
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    Out(NULL, "host: %s", text);
    fprintf(stderr, "host: %s\n", text);
    exit(2);
}

/* Text with control bytes, quotes and backslashes escaped, so it stays on one line. */
static const char* Escaped(const char* text)
{
    static char out[8192];
    size_t n = 0;
    for (const unsigned char* p = (const unsigned char*)text; *p && n + 5 < sizeof out; p++)
    {
        if (*p == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (*p == '\r') { out[n++] = '\\'; out[n++] = 'r'; }
        else if (*p == '\t') { out[n++] = '\\'; out[n++] = 't'; }
        else if (*p == '"' || *p == '\\') { out[n++] = '\\'; out[n++] = (char)*p; }
        else if (*p < 0x20 || *p == 0x7F) n += (size_t)snprintf(out + n, 5, "\\x%02X", *p);
        else out[n++] = (char)*p;
    }
    out[n] = 0;
    return out;
}

static const char* Hex(const void* data, uint32_t bytes)
{
    static char out[2 * 1024 + 1];
    uint32_t n = bytes < 1024 ? bytes : 1024;
    for (uint32_t i = 0; i < n; i++) snprintf(out + 2 * i, 3, "%02X", ((const uint8_t*)data)[i]);
    out[2 * n] = 0;
    return out;
}

/* ---- files ------------------------------------------------------------------------------------------------------- */

static const wchar_t* Wide(const char* utf8)
{
    static wchar_t out[4][PATH_BYTES];
    static int next;
    wchar_t* w = out[next++ & 3];
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, PATH_BYTES)) w[0] = 0;
    return w;
}

static const char* InWork(const char* relative)
{
    static char out[4][PATH_BYTES];
    static int next;
    char* path = out[next++ & 3];
    snprintf(path, PATH_BYTES, "%s\\%s", g_work, relative);
    for (char* p = path; *p; p++) if (*p == '/') *p = '\\';
    return path;
}

static void MakeFolders(const char* path, int last_too)
{
    char part[PATH_BYTES];
    snprintf(part, sizeof part, "%s", path);
    for (char* p = part + 3; *p; p++)
        if (*p == '\\')
        {
            *p = 0;
            CreateDirectoryW(Wide(part), NULL);
            *p = '\\';
        }
    if (last_too) CreateDirectoryW(Wide(part), NULL);
}

/* A file's bytes (malloc'd, a 0 after them), or NULL. */
static char* ReadAll(const char* path, DWORD* size)
{
    HANDLE file = CreateFileW(Wide(path), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFileSize(file, NULL), got = 0;
    char* data = (char*)malloc((size_t)n + 1);
    if (!ReadFile(file, data, n, &got, NULL)) got = 0;
    CloseHandle(file);
    data[got] = 0;
    if (size != NULL) *size = got;
    return data;
}

static void WriteAll(const char* path, const char* data, size_t size)
{
    MakeFolders(path, 0);
    HANDLE file = CreateFileW(Wide(path), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written = 0;
    if (file == INVALID_HANDLE_VALUE || !WriteFile(file, data, (DWORD)size, &written, NULL) || written != size)
        Fail("could not write %s (error %lu)", path, GetLastError());
    CloseHandle(file);
}

static void PrintFile(const char* relative)
{
    DWORD size = 0;
    char* data = ReadAll(InWork(relative), &size);
    if (data == NULL) { Out(NULL, "missing"); return; }
    if (size == 0) Out(NULL, "(empty)");
    char line[4096];
    size_t n = 0;
    for (DWORD i = 0; i < size; i++)
    {
        unsigned char c = (unsigned char)data[i];
        if (c == '\r' || c == '\n') { line[n++] = '\\'; line[n++] = c == '\r' ? 'r' : 'n'; }
        else if (c == '\\') { line[n++] = '\\'; line[n++] = '\\'; }
        else if (c < 0x20 || c >= 0x7F) n += (size_t)snprintf(line + n, 5, "\\x%02X", c);
        else line[n++] = (char)c;
        if (c == '\n' || i + 1 == size || n + 8 > sizeof line)
        {
            line[n] = 0;
            Out(NULL, "| %s", line);
            n = 0;
        }
    }
    free(data);
}

static int ByName(const void* a, const void* b) { return strcmp((const char*)a, (const char*)b); }

static void PrintFolder(const char* relative)
{
    static char names[256][260];
    int count = 0;
    char pattern[PATH_BYTES];
    snprintf(pattern, sizeof pattern, "%s\\*", InWork(relative));
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(Wide(pattern), &found);
    if (find == INVALID_HANDLE_VALUE) { Out(NULL, "missing"); return; }
    do
    {
        char name[260];
        WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof name - 1, NULL, NULL);
        if (!strcmp(name, ".") || !strcmp(name, "..") || count == 256) continue;
        snprintf(names[count++], sizeof names[0], "%s%s", name,
                 (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? "\\" : "");
    } while (FindNextFileW(find, &found));
    FindClose(find);
    qsort(names, (size_t)count, sizeof names[0], ByName); /* FindNextFile promises no order */
    if (count == 0) Out(NULL, "(empty)");
    for (int i = 0; i < count; i++) Out(NULL, "%s", names[i]);
}

/* ---- the screens ------------------------------------------------------------------------------------------------- */

/* The modal screen that has the mouse and keys: the last one opening or open, as the real host picks it. */
static int Capturing(void)
{
    for (int i = g_screen_count - 1; i >= 0; i--)
        if ((g_screens[i].def.flags & HF_SCREEN_MODAL) && (g_screens[i].state == OPENING || g_screens[i].state == OPEN))
            return i + 1;
    return 0;
}

static void FollowCapture(void)
{
    int captured = Capturing() != 0;
    if (captured == g_captured) return;
    g_captured = captured;
    if (captured)
    {
        /* the real host starts a screen with no buttons held and nothing pending */
        float x = g_pending.x, y = g_pending.y;
        memset(&g_pending, 0, sizeof g_pending);
        g_pending.x = x;
        g_pending.y = y;
    }
}

static void Show(int id, int open)
{
    Screen* s = &g_screens[id - 1];
    if (open && s->state == CLOSED) s->state = OPENING;
    else if (open && s->state == CLOSING) s->state = OPEN;
    else if (!open && s->state == OPENING) s->state = CLOSED; /* never shown: no callbacks */
    else if (!open && s->state == OPEN) s->state = CLOSING;
    FollowCapture();
}

/* A key pressed in the game's window: a screen's own key, Esc on the modal screen, or a key for that screen. */
static void KeyPressed(uint32_t key)
{
    for (int i = 0; i < g_screen_count; i++)
    {
        Screen* s = &g_screens[i];
        if (s->def.key != key || s->mod->gone) continue;
        g_calling = s->mod;
        int refused = s->state == CLOSED && s->def.can_open != NULL && !s->def.can_open(s->def.user);
        g_calling = NULL;
        if (refused) break;
        Show(i + 1, s->state == CLOSED || s->state == CLOSING);
        return;
    }
    if (key == VK_ESCAPE && g_captured) { Show(Capturing(), 0); return; }
    if (!g_captured) { Out(NULL, "(no screen has the input)"); return; }
    if (g_pending.key_count < 16) g_pending.keys[g_pending.key_count++] = key;
}

static void MouseButton(uint32_t button, int down)
{
    if (!g_captured) { Out(NULL, "(no screen has the input)"); return; }
    if (down) { g_pending.down |= button; g_pending.pressed |= button; }
    else { g_pending.down &= ~button; g_pending.released |= button; }
}

/* %.3f would print a float that rounds to zero from below as -0.000. */
static double N(float v) { return v > -0.0005f && v < 0.0005f ? 0.0 : (double)v; }

static float TextWidth(const char* utf8, float size, uint32_t face)
{
    return 0.55f * size * (float)strlen(utf8) * (face == HF_FACE_TITLE ? 1.1f : 1.0f);
}

static void DrawRect(float x0, float y0, float x1, float y1, HfColour fill, HfColour outline, float thickness)
{
    DrawOut("rect %.3f %.3f %.3f %.3f %08X %08X %.3f", N(x0), N(y0), N(x1), N(y1), fill, outline, N(thickness));
}

static const char* Points(const HfPoint* points, uint32_t count)
{
    static char out[4096];
    size_t n = 0;
    out[0] = 0;
    for (uint32_t i = 0; i < count && n + 40 < sizeof out; i++)
        n += (size_t)snprintf(out + n, sizeof out - n, " %.3f,%.3f", N(points[i].x), N(points[i].y));
    return out;
}

static void DrawLines(const HfPoint* points, uint32_t count, HfColour colour, float thickness, int closed)
{
    DrawOut("lines %u%s %08X %.3f %d", count, Points(points, count), colour, N(thickness), closed);
}

static void DrawPolygon(const HfPoint* points, uint32_t count, HfColour fill)
{
    DrawOut("polygon %u%s %08X", count, Points(points, count), fill);
}

static void DrawCircle(float x, float y, float radius, HfColour fill, HfColour outline, float thickness)
{
    DrawOut("circle %.3f %.3f %.3f %08X %08X %.3f", N(x), N(y), N(radius), fill, outline, N(thickness));
}

static float DrawText_(float x, float y, const char* utf8, float size, uint32_t face, uint32_t align, HfColour colour)
{
    DrawOut("text %.3f %.3f \"%s\" %.3f %u %u %08X", N(x), N(y), Escaped(utf8), N(size), face, align, colour);
    return TextWidth(utf8, size, face);
}

static HfImage* ImageCreate(uint32_t width, uint32_t height, const void* rgba)
{
    DrawOut("image_create %u %u -> %u", width, height, g_images + 1);
    return (HfImage*)(uintptr_t)++g_images;
}

static void ImageUpdate(HfImage* image, const void* rgba) { DrawOut("image_update %u", (uint32_t)(uintptr_t)image); }
static void ImageFree(HfImage* image) { DrawOut("image_free %u", (uint32_t)(uintptr_t)image); }

static void DrawImage(HfImage* image, const HfRect* box, const HfRect* part, HfColour tint)
{
    HfRect all = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (part == NULL) part = &all;
    DrawOut("image %u %.3f %.3f %.3f %.3f part %.3f %.3f %.3f %.3f %08X", (uint32_t)(uintptr_t)image, N(box->x0),
            N(box->y0), N(box->x1), N(box->y1), N(part->x0), N(part->y0), N(part->x1), N(part->y1), tint);
}

static void ClipPush(float x0, float y0, float x1, float y1)
{
    DrawOut("clip_push %.3f %.3f %.3f %.3f", N(x0), N(y0), N(x1), N(y1));
}

static void ClipPop(void) { DrawOut("clip_pop"); }

static void Backdrop(float dim, float desaturate, float blur)
{
    DrawOut("backdrop %.3f %.3f %.3f", N(dim), N(desaturate), N(blur));
}

static void HidePointer(void) { DrawOut("hide_pointer"); }

static const HfDraw kDraw = { sizeof(HfDraw), 1920.0f, 1080.0f, 1.0f, DrawRect, DrawLines, DrawPolygon, DrawCircle,
                              DrawText_, TextWidth, ImageCreate, ImageUpdate, ImageFree, DrawImage, ClipPush, ClipPop,
                              Backdrop, HidePointer };

static void DrawScreen(int id, int capturing)
{
    Screen* s = &g_screens[id - 1];
    if (s->mod->gone)
    {
        /* a mod taken out gets no more calls: its screen closes without them */
        if (s->state == OPEN || s->state == CLOSING) Out(s->mod, "closed: %d (its mod is gone)", id);
        s->state = CLOSED;
        FollowCapture();
        return;
    }
    g_calling = s->mod;
    if (s->state == OPENING)
    {
        s->state = OPEN;
        Out(s->mod, "opened: %d 1", id);
        if (s->def.opened != NULL) s->def.opened(s->def.user, 1);
    }
    int seen = s->state;
    if (seen != OPEN && seen != CLOSING)
    {
        g_calling = NULL;
        return;
    }
    HfInput input;
    memset(&input, 0, sizeof input);
    input.size = sizeof input;
    input.x = g_pending.x;
    input.y = g_pending.y;
    if (id == capturing && seen != CLOSING)
    {
        input.wheel = g_pending.wheel;
        input.down = g_pending.down;
        input.pressed = g_pending.pressed;
        input.released = g_pending.released;
        input.key_count = g_pending.key_count;
        memcpy(input.keys, g_pending.keys, sizeof input.keys);
        g_pending.pressed = g_pending.released = g_pending.key_count = 0;
        g_pending.wheel = 0.0f;
    }
    input.closing = seen == CLOSING;
    char keys[128] = "";
    for (uint32_t i = 0, n = 0; i < input.key_count; i++)
        n += (uint32_t)snprintf(keys + n, sizeof keys - n, "%s0x%02X", i ? " " : "", input.keys[i]);
    DrawOut("frame %u screen %d: mouse %.3f %.3f down %u pressed %u released %u wheel %.3f keys [%s] closing %u",
            g_frame, id, N(input.x), N(input.y), input.down, input.pressed, input.released, N(input.wheel), keys,
            input.closing);
    int again = s->def.draw(s->def.user, &kDraw, &input, 1.0f / 60.0f);
    if (!again)
    {
        s->state = s->state != seen ? OPENING : CLOSED; /* shown again while it closed: it opens again */
        FollowCapture();
        Out(s->mod, "closed: %d", id);
        if (s->def.opened != NULL) s->def.opened(s->def.user, 0);
    }
    g_calling = NULL;
}

/* ---- the fake API ------------------------------------------------------------------------------------------------ */

/* Every HfApi slot without a fake of its own. On x64 the caller cleans up, so one function without parameters can
 * stand in for any of the signatures. */
static uint64_t Unused(void) { return 0; }
static uint64_t Refused(void) { return 1; }

static void ApiLog(HfMod* mod, const char* format, ...)
{
    char text[4096];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    snprintf(mod->last_log, sizeof mod->last_log, "%s", text);
    for (char* p = text; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
    Out(mod, "log: %s", text);
}

static const char* ApiBuildId(void) { return "25480438"; }
static const char* ApiModId(HfMod* mod) { return mod->id; }
static const char* ApiModFolder(HfMod* mod) { return mod->folder; }
static const char* ApiLastLog(HfMod* mod) { return mod->last_log; }
static const char* ApiLogsFolder(HfMod* mod) { return InWork("logs"); }

static const char* const kEvents[] = { "", "game_loaded", "network_ready", "entities_ready", "projectiles_ready",
                                       "mods_changed", "session_end" };

static int ApiOn(HfMod* mod, HfEvent event, HfEventCallback callback, void* user)
{
    if (callback == NULL || event < 1 || event > 6 || g_event_count == MAX_CALLBACKS) return 1;
    Out(mod, "on: %s", kEvents[event]);
    g_event_calls[g_event_count].mod = mod;
    g_event_calls[g_event_count].event = event;
    g_event_calls[g_event_count].call = callback;
    g_event_calls[g_event_count++].user = user;
    if (g_fired[event] && event <= HF_EVENT_PROJECTILES_READY) callback(mod, event, user); /* it already happened */
    return 0;
}

static uintptr_t ApiModuleBase(const char* module, size_t* size)
{
    int game = g_game_on && module != NULL && _stricmp(module, "game.dll") == 0;
    Out(g_calling, "module_base: %s -> %s", module != NULL ? module : "(null)", game ? "game" : "0");
    if (size != NULL) *size = game ? GAME_SIZE : 0;
    return game ? (uintptr_t)g_game : 0;
}

static int InGame(uintptr_t address) { return g_game != NULL && address - (uintptr_t)g_game < GAME_SIZE; }

static int ApiCodeMatches(uintptr_t address, const char* pattern)
{
    if (InGame(address))
        Out(g_calling, "code_matches: 0x%X \"%s\" -> %d", (unsigned)(address - (uintptr_t)g_game), pattern, g_game_on);
    else Out(g_calling, "code_matches: outside the game \"%s\" -> 0", pattern);
    return g_game_on && InGame(address);
}

static int ApiHookEx(HfMod* mod, uintptr_t target, void* detour, void** original, int32_t priority)
{
    if (InGame(target)) Out(mod, "hook: 0x%X priority %d", (unsigned)(target - (uintptr_t)g_game), priority);
    else Out(mod, "hook: outside the game priority %d", priority);
    if (original != NULL) *original = (void*)Unused;
    return 0;
}

static int ApiHook(HfMod* mod, uintptr_t target, void* detour, void** original)
{
    return ApiHookEx(mod, target, detour, original, 0);
}

static int ApiOnGameThread(HfMod* mod, HfTickCallback callback, void* user)
{
    if (callback == NULL || g_tick_count == MAX_CALLBACKS) return 0;
    Out(mod, "on_game_thread");
    g_ticks[g_tick_count].mod = mod;
    g_ticks[g_tick_count].call = callback;
    g_ticks[g_tick_count++].user = user;
    return 1;
}

static int ApiSubscribe(HfMod* mod, uint32_t kind, HfListener listener, void* user, int32_t priority)
{
    Out(mod, "subscribe: kind %u priority %d", kind, priority);
    return listener != NULL;
}

static uint32_t ApiGameState(HfMod* mod) { return g_state; }
static void ApiSession(HfMod* mod, HfSession* out) { *out = g_session; }

static int ApiSend(HfMod* mod, uint64_t to, const void* data, uint32_t bytes)
{
    Out(mod, "send: to %llX %s", (unsigned long long)to, Hex(data, bytes));
    return 0;
}

static int FindRow(uint64_t key)
{
    for (int i = 0; i < g_row_count; i++) if (g_rows[i].key == key) return i;
    return -1;
}

static void SetRow(uint64_t key, const void* value, uint32_t bytes)
{
    int i = FindRow(key);
    if (bytes == 0)
    {
        if (i >= 0) g_rows[i] = g_rows[--g_row_count];
        return;
    }
    if (i < 0 && g_row_count == MAX_ROWS) Fail("the shared table is full");
    if (i < 0) i = g_row_count++;
    g_rows[i].key = key;
    g_rows[i].bytes = bytes;
    memcpy(g_rows[i].value, value, bytes);
}

/* Only the host's rows are taken, as the real table has it. */
static int ApiShareSet(HfMod* mod, uint64_t key, const void* value, uint32_t bytes)
{
    int refused = g_share_refuse || g_session.role != HF_SESSION_HOST || bytes > 64;
    Out(mod, "share_set: %llX %s%s", (unsigned long long)key, Hex(value, bytes), refused ? " (refused)" : "");
    if (!refused) SetRow(key, value, bytes);
    return refused;
}

static uint32_t ApiShareGet(HfMod* mod, uint64_t key, void* value, uint32_t capacity)
{
    int i = FindRow(key);
    if (i < 0) return 0;
    memcpy(value, g_rows[i].value, g_rows[i].bytes < capacity ? g_rows[i].bytes : capacity);
    return g_rows[i].bytes;
}

static int ApiAddScreen(HfMod* mod, const HfScreen* screen)
{
    int id = 0;
    if (screen != NULL && screen->size >= offsetof(HfScreen, opened) && screen->draw != NULL && screen->key <= 0xFE &&
        g_screen_count < MAX_SCREENS)
    {
        id = g_screen_count + 1;
        for (int i = 0; i < g_screen_count; i++)
            if (screen->key != 0 && g_screens[i].def.key == screen->key) id = 0; /* another screen's key */
    }
    if (id != 0)
    {
        Screen* s = &g_screens[g_screen_count++];
        memset(s, 0, sizeof *s);
        memcpy(&s->def, screen, screen->size < sizeof s->def ? screen->size : sizeof s->def);
        snprintf(s->name, sizeof s->name, "%s", screen->name != NULL ? screen->name : "");
        s->mod = mod;
    }
    Out(mod, "add_screen: \"%s\" flags %u key 0x%02X -> %d",
        screen != NULL && screen->name != NULL ? Escaped(screen->name) : "", screen != NULL ? screen->flags : 0,
        screen != NULL ? screen->key : 0, id);
    return id;
}

static void ApiScreenShow(HfMod* mod, int id, int open)
{
    Out(mod, "screen_show: %d %d", id, open);
    if (id < 1 || id > g_screen_count || g_screens[id - 1].mod != mod)
    {
        ApiLog(mod, "screen_show(%d): not a screen of this mod", id);
        return;
    }
    Show(id, open);
}

static void MakeApi(void)
{
    void** slots = (void**)(void*)((char*)&g_api + 8);
    for (size_t i = 0; i < (sizeof g_api - 8) / sizeof(void*); i++) slots[i] = (void*)Unused;
    g_api.version = HF_MOD_SDK_VERSION;
    g_api.size = sizeof g_api;
    g_api.log = ApiLog;
    g_api.build_id = ApiBuildId;
    g_api.mod_id = ApiModId;
    g_api.mod_folder = ApiModFolder;
    g_api.last_log = ApiLastLog;
    g_api.logs_folder = ApiLogsFolder;
    g_api.on = ApiOn;
    g_api.module_base = ApiModuleBase;
    g_api.code_matches = ApiCodeMatches;
    g_api.hook = ApiHook;
    g_api.hook_ex = ApiHookEx;
    g_api.on_game_thread = ApiOnGameThread;
    g_api.subscribe = ApiSubscribe;
    g_api.game_state = ApiGameState;
    g_api.session = ApiSession;
    g_api.send = ApiSend;
    g_api.share_set = ApiShareSet;
    g_api.share_get = ApiShareGet;
    g_api.add_screen = ApiAddScreen;
    g_api.screen_show = ApiScreenShow;
    /* there is no game memory behind these: they fail instead of answering 0, which means done */
    g_api.read = (int (*)(uintptr_t, void*, size_t))(void*)Refused;
    g_api.write = (int (*)(uintptr_t, const void*, size_t))(void*)Refused;
    g_api.read_code = (int (*)(uintptr_t, void*, size_t))(void*)Refused;
    g_api.write_u32_if = (int (*)(HfMod*, uintptr_t, uint32_t, uint32_t))(void*)Refused;
}

/* ---- the fake Win32 ---------------------------------------------------------------------------------------------- */

#define GAME_WINDOW ((HWND)(uintptr_t)0x1001)
#define OTHER_WINDOW ((HWND)(uintptr_t)0x2002)

static int KeyHeld(int key)
{
    if (key < 0 || key > 255) return 0;
    if (key == VK_CONTROL) return g_keys[VK_CONTROL] || g_keys[VK_LCONTROL] || g_keys[VK_RCONTROL];
    if (key == VK_SHIFT) return g_keys[VK_SHIFT] || g_keys[VK_LSHIFT] || g_keys[VK_RSHIFT];
    if (key == VK_MENU) return g_keys[VK_MENU] || g_keys[VK_LMENU] || g_keys[VK_RMENU];
    return g_keys[key];
}

static SHORT WINAPI FakeGetAsyncKeyState(int key) { return KeyHeld(key) ? (SHORT)0x8000 : 0; }
static HWND WINAPI FakeGetForegroundWindow(void) { return g_focus ? GAME_WINDOW : OTHER_WINDOW; }

static DWORD WINAPI FakeGetWindowThreadProcessId(HWND window, DWORD* process)
{
    if (process != NULL) *process = window == GAME_WINDOW ? GetCurrentProcessId() : 4;
    return 1;
}

static ULONGLONG WINAPI FakeGetTickCount64(void) { return g_clock; }

/* Key names come from the keyboard layout, so they are faked: a key's scan code is its virtual-key code, and codes
 * Windows gives no key have none. */
static UINT WINAPI FakeMapVirtualKeyA(UINT code, UINT type)
{
    if (type != MAPVK_VK_TO_VSC) return 0;
    if (code == 0 || code > 0xFE || (code >= 0x88 && code <= 0x8F) || (code >= 0xC1 && code <= 0xDA)) return 0;
    return code;
}

static int WINAPI FakeGetKeyNameTextA(LONG lparam, LPSTR out, int size)
{
    static const struct { uint32_t key; const char* name; } kNames[] = {
        { VK_BACK, "Backspace" }, { VK_TAB, "Tab" }, { VK_RETURN, "Enter" }, { VK_SPACE, "Space" },
        { VK_PRIOR, "Page Up" }, { VK_NEXT, "Page Down" }, { VK_END, "End" }, { VK_HOME, "Home" },
        { VK_LEFT, "Left" }, { VK_UP, "Up" }, { VK_RIGHT, "Right" }, { VK_DOWN, "Down" },
        { VK_INSERT, "Insert" }, { VK_DELETE, "Delete" }, { VK_CAPITAL, "Caps Lock" },
    };
    uint32_t key = ((uint32_t)lparam >> 16) & 0xFF;
    char name[32];
    snprintf(name, sizeof name, "VK %02X", key);
    if (key >= VK_F1 && key <= VK_F24) snprintf(name, sizeof name, "F%u", key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) snprintf(name, sizeof name, "Num %u", key - VK_NUMPAD0);
    for (size_t i = 0; i < sizeof kNames / sizeof kNames[0]; i++)
        if (kNames[i].key == key) snprintf(name, sizeof name, "%s", kNames[i].name);
    char text[48];
    snprintf(text, sizeof text, "%s%s", name, (lparam & (1 << 24)) ? " (ext)" : ""); /* the extended-key bit */
    if (size <= 0) return 0;
    lstrcpynA(out, text, size);
    return lstrlenA(out);
}

/* A mod that reached its low-level hooks would put them on this desktop's real mouse and keyboard. Not printed: the
 * call comes from a thread of the mod's, at no fixed place in the transcript. */
static HHOOK WINAPI FakeSetWindowsHookExW(int kind, HOOKPROC proc, HINSTANCE module, DWORD thread)
{
    return (HHOOK)(uintptr_t)(0x3000 + kind);
}

static BOOL WINAPI FakeUnhookWindowsHookEx(HHOOK hook) { return TRUE; }

/* File mappings are the real ones, but the host keeps their handles and views: FreeLibrary lets go of neither, and a
 * mapping with a name would still be there for the next game (restart). The process id in a name is printed as <pid>. */
static HANDLE WINAPI FakeCreateFileMappingA(HANDLE file, SECURITY_ATTRIBUTES* security, DWORD protect, DWORD size_high,
                                            DWORD size_low, const char* name)
{
    HANDLE mapping = CreateFileMappingA(file, security, protect, size_high, size_low, name);
    DWORD error = GetLastError();
    if (mapping != NULL && g_mapping_count < MAX_MAPPINGS) g_mappings[g_mapping_count++] = mapping;
    char shown[PATH_BYTES], pid[16];
    snprintf(shown, sizeof shown, "%s", name != NULL ? name : "(no name)");
    snprintf(pid, sizeof pid, "%lu", GetCurrentProcessId());
    char* at = strstr(shown, pid);
    if (at != NULL)
    {
        char rest[PATH_BYTES];
        snprintf(rest, sizeof rest, "%s", at + strlen(pid));
        snprintf(at, sizeof shown - (size_t)(at - shown), "<pid>%s", rest);
    }
    Out(g_calling, "file_mapping: %s %lu bytes -> %s", shown, size_low,
        mapping == NULL ? "refused" : error == ERROR_ALREADY_EXISTS ? "opened" : "created");
    SetLastError(error);
    return mapping;
}

static void* WINAPI FakeMapViewOfFile(HANDLE mapping, DWORD access, DWORD offset_high, DWORD offset_low, SIZE_T bytes)
{
    void* view = MapViewOfFile(mapping, access, offset_high, offset_low, bytes);
    DWORD error = GetLastError();
    if (view != NULL && g_view_count < MAX_MAPPINGS) g_views[g_view_count++] = view;
    SetLastError(error);
    return view;
}

static const struct { const char* name; void* fake; int needed; } kImports[] = {
    { "GetAsyncKeyState", (void*)FakeGetAsyncKeyState, 1 },
    { "GetTickCount64", (void*)FakeGetTickCount64, 1 },
    { "GetForegroundWindow", (void*)FakeGetForegroundWindow, 0 },
    { "GetWindowThreadProcessId", (void*)FakeGetWindowThreadProcessId, 0 },
    { "MapVirtualKeyA", (void*)FakeMapVirtualKeyA, 0 },
    { "GetKeyNameTextA", (void*)FakeGetKeyNameTextA, 0 },
    { "SetWindowsHookExW", (void*)FakeSetWindowsHookExW, 0 },
    { "UnhookWindowsHookEx", (void*)FakeUnhookWindowsHookEx, 0 },
    { "CreateFileMappingA", (void*)FakeCreateFileMappingA, 0 },
    { "MapViewOfFile", (void*)FakeMapViewOfFile, 0 },
};

/* Points the DLL's imports of the functions above at the fakes. A DLL that imports neither GetAsyncKeyState nor
 * GetTickCount64 is named on stderr: a scenario's keys and clock would do nothing to it. */
static void PatchImports(HfMod* mod)
{
    uint8_t* base = (uint8_t*)mod->dll;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    int found[sizeof kImports / sizeof kImports[0]] = { 0 };
    if (dir.VirtualAddress != 0)
        for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name != 0; d++)
        {
            /* the names are in the first table only: the second holds addresses once the DLL is loaded */
            if (d->OriginalFirstThunk == 0) continue;
            IMAGE_THUNK_DATA64* names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
            IMAGE_THUNK_DATA64* slots = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
            for (; names->u1.AddressOfData != 0; names++, slots++)
            {
                if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
                const char* name = ((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name;
                for (size_t i = 0; i < sizeof kImports / sizeof kImports[0]; i++)
                {
                    if (strcmp(name, kImports[i].name) != 0) continue;
                    DWORD old = 0;
                    VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
                    slots->u1.Function = (ULONGLONG)(uintptr_t)kImports[i].fake;
                    VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
                    found[i] = 1;
                }
            }
        }
    for (size_t i = 0; i < sizeof kImports / sizeof kImports[0]; i++)
        if (kImports[i].needed && !found[i])
            fprintf(stderr, "host: %s does not import %s\n", mod->dll_path, kImports[i].name);
}

static LONG CALLBACK Crashed(EXCEPTION_POINTERS* info)
{
    DWORD code = info->ExceptionRecord->ExceptionCode;
    /* only faults: C++ exceptions and debugger notes pass through here too */
    if ((code & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    uintptr_t address = (uintptr_t)info->ExceptionRecord->ExceptionAddress;
    char name[PATH_BYTES] = "unknown";
    uintptr_t base = 0;
    HMODULE module = NULL;
    if (InGame(address))
    {
        strcpy(name, "game.dll");
        base = (uintptr_t)g_game;
    }
    else if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCWSTR)address, &module) && module != NULL)
    {
        char path[PATH_BYTES];
        if (GetModuleFileNameA(module, path, sizeof path))
        {
            const char* slash = strrchr(path, '\\');
            snprintf(name, sizeof name, "%s", slash != NULL ? slash + 1 : path);
        }
        base = (uintptr_t)module;
    }
    printf("CRASH %08lX at %s+0x%llX\n", code, name, (unsigned long long)(address - base));
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---- the mods ---------------------------------------------------------------------------------------------------- */

static void JsonText(const char* json, const char* key, char* out, size_t size)
{
    char quoted[64];
    out[0] = 0;
    snprintf(quoted, sizeof quoted, "\"%s\"", key);
    const char* v = strstr(json, quoted);
    if (v != NULL) v = strchr(v + strlen(quoted), ':');
    if (v != NULL) v = strchr(v, '"');
    if (v == NULL) return;
    size_t n = 0;
    for (v++; v[n] && v[n] != '"' && n < size - 1; n++) out[n] = v[n];
    out[n] = 0;
}

/* The mod's folder under <work>\mods, with a copy of the manifest beside the DLL when there is one. */
static void AddMod(const char* dll)
{
    if (g_mod_count == MAX_MODS) Fail("too many DLLs");
    HfMod* mod = &g_mods[g_mod_count];
    mod->api = &g_api;
    mod->index = g_mod_count + 1;
    wchar_t full[PATH_BYTES];
    if (!GetFullPathNameW(Wide(dll), PATH_BYTES, full, NULL)) Fail("no such path: %s", dll);
    WideCharToMultiByte(CP_UTF8, 0, full, -1, mod->dll_path, sizeof mod->dll_path, NULL, NULL);
    char manifest[PATH_BYTES], stem[128];
    char* slash = strrchr(mod->dll_path, '\\');
    snprintf(stem, sizeof stem, "%s", slash + 1);
    if (strrchr(stem, '.') != NULL) *strrchr(stem, '.') = 0;
    snprintf(manifest, sizeof manifest, "%.*s\\hellforge-mod.json", (int)(slash - mod->dll_path), mod->dll_path);
    DWORD size = 0;
    char* json = ReadAll(manifest, &size);
    if (json != NULL) JsonText(json, "id", mod->id, sizeof mod->id);
    if (mod->id[0] == 0) snprintf(mod->id, sizeof mod->id, "%s", stem);
    const char* dot = strrchr(mod->id, '.');
    snprintf(mod->name, sizeof mod->name, "%s", dot != NULL ? dot + 1 : mod->id);
    for (int i = 0; i < g_mod_count; i++)
        if (_stricmp(g_mods[i].name, mod->name) == 0) snprintf(mod->name + strlen(mod->name), 8, "-%d", mod->index);
    snprintf(mod->folder, sizeof mod->folder, "%s\\mods\\%s", g_work, mod->name);
    MakeFolders(mod->folder, 1);
    if (json != NULL)
    {
        char copy[PATH_BYTES];
        snprintf(copy, sizeof copy, "%s\\hellforge-mod.json", mod->folder);
        WriteAll(copy, json, size);
        free(json);
    }
    /* the kit's own manifest, beside HellForge's */
    snprintf(manifest, sizeof manifest, "%.*s\\hmk-mod.json", (int)(slash - mod->dll_path), mod->dll_path);
    json = ReadAll(manifest, &size);
    if (json != NULL)
    {
        char copy[PATH_BYTES];
        snprintf(copy, sizeof copy, "%s\\hmk-mod.json", mod->folder);
        WriteAll(copy, json, size);
        free(json);
    }
    g_mod_count++;
}

static HfMod* ModAt(const char* argument)
{
    int n = argument != NULL ? atoi(argument) : 0;
    if (n < 1 || n > g_mod_count) Fail("no DLL %s", argument != NULL ? argument : "(none)");
    return &g_mods[n - 1];
}

static void Load(HfMod* mod)
{
    if (mod->dll != NULL) Fail("DLL %d is loaded already", mod->index);
    mod->dll = LoadLibraryW(Wide(mod->dll_path));
    if (mod->dll == NULL) Fail("LoadLibrary(%s) failed (error %lu)", mod->dll_path, GetLastError());
    PatchImports(mod);
    typedef int (*InitFn)(const HfApi*, HfMod*);
    InitFn init = (InitFn)(void*)GetProcAddress(mod->dll, "hellforge_mod_init");
    if (init == NULL) Fail("%s has no hellforge_mod_init", mod->dll_path);
    mod->loaded = 1;
    mod->gone = 0;
    g_calling = mod;
    int result = init(&g_api, mod);
    g_calling = NULL;
    Out(mod, "init returned %d", result);
    if (result != 0) mod->gone = 1; /* not loaded: no more calls into it */
}

/* What the loader revokes when a mod goes: its callbacks, and its screens close without a call. */
static void Revoke(HfMod* mod)
{
    mod->gone = 1;
    int kept = 0;
    for (int i = 0; i < g_event_count; i++) if (g_event_calls[i].mod != mod) g_event_calls[kept++] = g_event_calls[i];
    g_event_count = kept;
    kept = 0;
    for (int i = 0; i < g_tick_count; i++) if (g_ticks[i].mod != mod) g_ticks[kept++] = g_ticks[i];
    g_tick_count = kept;
    for (int i = 0; i < g_screen_count; i++) if (g_screens[i].mod == mod) Show(i + 1, 0);
}

static void Unload(HfMod* mod)
{
    if (!mod->loaded || mod->gone) Fail("DLL %d is not loaded", mod->index);
    typedef int (*UnloadFn)(const HfApi*, HfMod*, uint32_t);
    UnloadFn unload = (UnloadFn)(void*)GetProcAddress(mod->dll, "hellforge_mod_unload");
    g_calling = mod;
    if (unload == NULL) Out(mod, "no hellforge_mod_unload");
    else Out(mod, "unload returned %d", unload(&g_api, mod, HF_UNLOAD_REMOVE));
    g_calling = NULL;
    Revoke(mod);
}

static void Restart(void)
{
    for (int i = 0; i < g_mod_count; i++)
    {
        HfMod* mod = &g_mods[i];
        if (mod->dll == NULL) continue;
        FreeLibrary(mod->dll);
        /* a DLL that stays in memory keeps its state, and the next load would not be a new start */
        const char* slash = strrchr(mod->dll_path, '\\');
        if (GetModuleHandleW(Wide(slash + 1)) != NULL) Out(mod, "still loaded after FreeLibrary");
        mod->dll = NULL;
        mod->loaded = mod->gone = 0;
        mod->last_log[0] = 0;
    }
    for (int i = 0; i < g_view_count; i++) UnmapViewOfFile(g_views[i]);
    for (int i = 0; i < g_mapping_count; i++) CloseHandle(g_mappings[i]);
    g_view_count = g_mapping_count = 0;
    g_event_count = g_tick_count = g_screen_count = g_captured = 0;
    memset(g_fired, 0, sizeof g_fired);
    float x = g_pending.x, y = g_pending.y;
    memset(&g_pending, 0, sizeof g_pending);
    g_pending.x = x;
    g_pending.y = y;
}

/* ---- the scenario ------------------------------------------------------------------------------------------------ */

static uint32_t ParseKey(const char* text)
{
    static const struct { const char* name; uint32_t key; } kNames[] = {
        { "ctrl", VK_CONTROL }, { "control", VK_CONTROL }, { "shift", VK_SHIFT }, { "alt", VK_MENU },
        { "lctrl", VK_LCONTROL }, { "rctrl", VK_RCONTROL }, { "lshift", VK_LSHIFT }, { "rshift", VK_RSHIFT },
        { "lalt", VK_LMENU }, { "ralt", VK_RMENU }, { "lwin", VK_LWIN }, { "esc", VK_ESCAPE }, { "escape", VK_ESCAPE },
        { "plus", VK_OEM_PLUS }, { "minus", VK_OEM_MINUS }, { "add", VK_ADD }, { "subtract", VK_SUBTRACT },
        { "enter", VK_RETURN }, { "tab", VK_TAB }, { "space", VK_SPACE }, { "up", VK_UP }, { "down", VK_DOWN },
        { "left", VK_LEFT }, { "right", VK_RIGHT }, { "pageup", VK_PRIOR }, { "pagedown", VK_NEXT },
        { "home", VK_HOME }, { "end", VK_END }, { "insert", VK_INSERT }, { "delete", VK_DELETE },
        { "lbutton", VK_LBUTTON }, { "rbutton", VK_RBUTTON }, { "mbutton", VK_MBUTTON },
    };
    if (text == NULL) Fail("a key is missing");
    size_t length = strlen(text);
    if (length == 1 && ((text[0] >= '0' && text[0] <= '9') || (text[0] >= 'A' && text[0] <= 'Z')))
        return (uint32_t)text[0];
    if (length == 1 && text[0] >= 'a' && text[0] <= 'z') return (uint32_t)(text[0] - 'a' + 'A');
    for (size_t i = 0; i < sizeof kNames / sizeof kNames[0]; i++)
        if (_stricmp(text, kNames[i].name) == 0) return kNames[i].key;
    char* end = NULL;
    unsigned long code = 0;
    if ((text[0] == 'f' || text[0] == 'F') && length > 1)
    {
        code = strtoul(text + 1, &end, 10);
        if (*end == 0 && code >= 1 && code <= 24) return VK_F1 + (uint32_t)code - 1;
    }
    code = strtoul(text, &end, _strnicmp(text, "0x", 2) == 0 ? 16 : 10);
    if (*end != 0 || code == 0 || code > 255) Fail("not a key: %s", text);
    return (uint32_t)code;
}

static int OnOff(const char* text)
{
    if (text != NULL && strcmp(text, "on") == 0) return 1;
    if (text == NULL || strcmp(text, "off") != 0) Fail("on or off, not %s", text != NULL ? text : "nothing");
    return 0;
}

static uint32_t Count(const char* text) { return text != NULL ? (uint32_t)strtoul(text, NULL, 10) : 1; }

static uint32_t Button(const char* text)
{
    if (text == NULL || strcmp(text, "left") == 0) return HF_MOUSE_LEFT;
    if (strcmp(text, "right") == 0) return HF_MOUSE_RIGHT;
    if (strcmp(text, "middle") != 0) Fail("not a mouse button: %s", text);
    return HF_MOUSE_MIDDLE;
}

static uint32_t HexBytes(const char* text, uint8_t* out, uint32_t capacity)
{
    uint32_t n = 0;
    for (; text[0] && text[1]; text += 2)
    {
        char pair[3] = { text[0], text[1], 0 };
        if (n == capacity) Fail("too many bytes");
        out[n++] = (uint8_t)strtoul(pair, NULL, 16);
    }
    return n;
}

static void Ticks(uint32_t times)
{
    for (; times > 0; times--)
        for (int i = 0, n = g_tick_count; i < n && i < g_tick_count; i++)
        {
            if (g_ticks[i].mod->gone) continue;
            g_calling = g_ticks[i].mod;
            g_ticks[i].call(g_ticks[i].mod, 1.0f / 60.0f, g_ticks[i].user);
            g_calling = NULL;
        }
}

static void Frames(uint32_t times)
{
    for (; times > 0; times--)
    {
        g_frame++;
        int capturing = Capturing();
        for (int i = 0, n = g_screen_count; i < n; i++) DrawScreen(i + 1, capturing);
    }
}

static void Run(char* line, char** rest_of_file)
{
    char* words[20];
    int count = 0;
    char copy[1024];
    snprintf(copy, sizeof copy, "%s", line);
    for (char* word = strtok(copy, " \t"); word != NULL && count < 20; word = strtok(NULL, " \t"))
        words[count++] = word;
    for (int i = count; i < 20; i++) words[i] = NULL;
    const char* command = words[0];
    Out(NULL, "> %s", line);

    if (!strcmp(command, "write"))
    {
        if (words[1] == NULL) Fail("write needs a path");
        const char* ending = words[2] != NULL && !strcmp(words[2], "lf") ? "\n" : "\r\n";
        static char text[65536];
        size_t n = 0;
        for (;;)
        {
            char* content = *rest_of_file;
            if (content == NULL) Fail("write %s has no END", words[1]);
            char* end = strchr(content, '\n');
            *rest_of_file = end != NULL ? end + 1 : NULL;
            if (end != NULL) *end = 0;
            size_t length = strlen(content);
            if (length != 0 && content[length - 1] == '\r') content[--length] = 0;
            if (!strcmp(content, "END")) break;
            if (n + length + 2 >= sizeof text) Fail("write %s is too long", words[1]);
            memcpy(text + n, content, length);
            n += length;
            n += (size_t)snprintf(text + n, 3, "%s", ending);
        }
        WriteAll(InWork(words[1]), text, n);
    }
    else if (!strcmp(command, "delete"))
    {
        if (words[1] == NULL || !DeleteFileW(Wide(InWork(words[1])))) Out(NULL, "missing");
    }
    else if (!strcmp(command, "file") && words[1] != NULL) PrintFile(words[1]);
    else if (!strcmp(command, "ls") && words[1] != NULL) PrintFolder(words[1]);
    else if (!strcmp(command, "load")) Load(ModAt(words[1]));
    else if (!strcmp(command, "unload")) Unload(ModAt(words[1]));
    else if (!strcmp(command, "drop"))
    {
        HfMod* mod = ModAt(words[1]);
        if (!mod->loaded || mod->gone) Fail("DLL %d is not loaded", mod->index);
        Revoke(mod);
    }
    else if (!strcmp(command, "restart")) Restart();
    else if (!strcmp(command, "game"))
    {
        g_game_on = OnOff(words[1]);
        /* reserved and zeroed; Windows backs only the pages something touches */
        if (g_game_on && g_game == NULL)
            g_game = (uint8_t*)VirtualAlloc(NULL, GAME_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (g_game_on && g_game == NULL) Fail("no memory for the game's block");
    }
    else if (!strcmp(command, "event"))
    {
        int event = 0;
        for (int i = 1; i <= 6; i++) if (words[1] != NULL && !strcmp(words[1], kEvents[i])) event = i;
        if (event == 0) Fail("not an event: %s", words[1] != NULL ? words[1] : "(none)");
        g_fired[event] = 1;
        for (int i = 0, n = g_event_count; i < n; i++)
        {
            if (g_event_calls[i].event != (HfEvent)event || g_event_calls[i].mod->gone) continue;
            g_calling = g_event_calls[i].mod;
            g_event_calls[i].call(g_event_calls[i].mod, (HfEvent)event, g_event_calls[i].user);
            g_calling = NULL;
        }
    }
    else if (!strcmp(command, "state"))
    {
        static const char* const kStates[] = { "none", "splash", "title", "ship", "mission", "prepare_ship",
                                               "prepare_mission" };
        if (words[1] == NULL) Fail("state needs a name or a number");
        g_state = (uint32_t)strtoul(words[1], NULL, 10);
        for (uint32_t i = 0; i < 7; i++) if (!strcmp(words[1], kStates[i])) g_state = i;
    }
    else if (!strcmp(command, "session"))
    {
        if (words[1] == NULL) Fail("session needs solo, host or joiner");
        memset(&g_session, 0, sizeof g_session);
        g_session.role = !strcmp(words[1], "host") ? HF_SESSION_HOST :
                         !strcmp(words[1], "joiner") ? HF_SESSION_JOINER : HF_SESSION_SOLO;
        if (g_session.role == HF_SESSION_SOLO && strcmp(words[1], "solo") != 0) Fail("not a role: %s", words[1]);
        g_session.version = words[2] != NULL ? (uint32_t)strtoul(words[2], NULL, 10) : 0;
        if (words[3] != NULL) snprintf(g_session.host, sizeof g_session.host, "%s", words[3]);
    }
    else if (!strcmp(command, "share"))
    {
        if (words[1] == NULL) Fail("share needs a key");
        uint8_t value[64];
        uint32_t bytes = 0;
        for (int i = 2; i < count; i++) bytes += HexBytes(words[i], value + bytes, 64 - bytes);
        SetRow(strtoull(words[1], NULL, 16), value, bytes);
    }
    else if (!strcmp(command, "share_refuse")) g_share_refuse = OnOff(words[1]);
    else if (!strcmp(command, "tick")) Ticks(Count(words[1]));
    else if (!strcmp(command, "tap"))
    {
        for (int i = 1; i < count; i++) g_keys[ParseKey(words[i])] = 1;
        Ticks(1);
        for (int i = 1; i < count; i++) g_keys[ParseKey(words[i])] = 0;
        Ticks(1);
    }
    else if (!strcmp(command, "time"))
    {
        if (words[1] == NULL || words[1][0] != '+') Fail("time needs +<ms>");
        g_clock += strtoull(words[1] + 1, NULL, 10);
    }
    else if (!strcmp(command, "key"))
    {
        if (words[1] == NULL || (strcmp(words[1], "down") != 0 && strcmp(words[1], "up") != 0))
            Fail("key needs down or up");
        g_keys[ParseKey(words[2])] = !strcmp(words[1], "down");
    }
    else if (!strcmp(command, "focus")) g_focus = OnOff(words[1]);
    else if (!strcmp(command, "mouse"))
    {
        if (words[2] == NULL) Fail("mouse needs x and y");
        g_pending.x = (float)atof(words[1]);
        g_pending.y = (float)atof(words[2]);
    }
    else if (!strcmp(command, "press")) MouseButton(Button(words[1]), 1);
    else if (!strcmp(command, "release")) MouseButton(Button(words[1]), 0);
    else if (!strcmp(command, "wheel"))
    {
        if (words[1] == NULL) Fail("wheel needs a number of notches");
        if (g_captured) g_pending.wheel += (float)atof(words[1]);
        else Out(NULL, "(no screen has the input)");
    }
    else if (!strcmp(command, "keys"))
    {
        for (int i = 1; i < count; i++) KeyPressed(ParseKey(words[i]));
    }
    else if (!strcmp(command, "frame")) Frames(Count(words[1]));
    else if (!strcmp(command, "click"))
    {
        if (words[2] == NULL) Fail("click needs x and y");
        g_pending.x = (float)atof(words[1]);
        g_pending.y = (float)atof(words[2]);
        MouseButton(HF_MOUSE_LEFT, 1);
        Frames(1);
        MouseButton(HF_MOUSE_LEFT, 0);
        Frames(1);
    }
    else if (!strcmp(command, "quiet")) g_quiet = OnOff(words[1]);
    else Fail("not a command: %s", line);
}

int main(void)
{
    int argc = 0;
    wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (wide == NULL || argc < 4)
    {
        fprintf(stderr, "host.exe <scenario file> <work folder> <dll> [<dll> ...]\n");
        return 2;
    }
    _setmode(_fileno(stdout), _O_BINARY); /* LF line ends, whatever the console wants */
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    AddVectoredExceptionHandler(1, Crashed);

    char scenario[PATH_BYTES], argument[PATH_BYTES];
    wchar_t work[PATH_BYTES];
    WideCharToMultiByte(CP_UTF8, 0, wide[1], -1, scenario, sizeof scenario, NULL, NULL);
    if (!GetFullPathNameW(wide[2], PATH_BYTES, work, NULL)) return 2;
    WideCharToMultiByte(CP_UTF8, 0, work, -1, g_work, sizeof g_work, NULL, NULL);
    size_t length = strlen(g_work);
    if (length > 3 && g_work[length - 1] == '\\') g_work[length - 1] = 0;
    MakeFolders(InWork("Local"), 1);
    SetEnvironmentVariableW(L"LOCALAPPDATA", Wide(InWork("Local")));
    MakeApi();
    for (int i = 3; i < argc; i++)
    {
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, argument, sizeof argument, NULL, NULL);
        AddMod(argument);
    }

    char* text = ReadAll(scenario, NULL);
    if (text == NULL) Fail("no scenario file %s", scenario);
    for (char* line = text; line != NULL;)
    {
        char* end = strchr(line, '\n');
        char* next = end != NULL ? end + 1 : NULL;
        if (end != NULL) *end = 0;
        size_t n = strlen(line);
        while (n != 0 && (line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t')) line[--n] = 0;
        while (*line == ' ' || *line == '\t') line++;
        if (*line != 0 && *line != '#') Run(line, &next);
        line = next;
    }
    fflush(stdout);
    /* no CRT exit: it would run the mods' DLL detach code, which is not part of any scenario */
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
