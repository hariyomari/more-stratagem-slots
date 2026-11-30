/* ---- settings ---------------------------------------------------------------------------------------------------- */

static uint32_t Clamp(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The player's own settings (g_own): from the settings file at the start, and from the settings menu after. The ones in
 * force are the globals above, set from these by ApplySettings, with slots and page_lock the host's while joined (see
 * "the host's settings").
 * The settings file is %LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini. HellForge gives the game a
 * %LOCALAPPDATA% of its own, in its folder (userdata\environment\Local, or a copy of it in the session's folder with the
 * sandbox on, copied back when the game closes), which the game can write while it runs; the mods folder is held
 * read-only for the whole session. Until 0.4.0 the settings were in mods\more-stratagem-slots.ini: while that file is
 * there, its settings are copied into the new file at every start (it is the one a player edits by habit), and the new
 * file says so at its top. */
typedef struct
{
    uint32_t slots, collapse_rows, key_prev, key_next, menu_key; /* keys: Windows virtual-key codes */
    uint32_t menu_mods; /* MOD_...: held with menu_key */
    uint8_t collapse, collapse_animate, wheel, wheel_invert, page_lock, page_added, page_rearm;
    uint8_t unused; /* 0: no padding, so the menu compares two with memcmp */
} Settings;
#define KEYMOD_CTRL 1u
#define KEYMOD_SHIFT 2u
#define KEYMOD_ALT 4u
static const Settings kDefaults = { 8, 2, 'Q', 'E', VK_OEM_PLUS, KEYMOD_CTRL, 1, 1, 1, 0, 0, 1, 1, 0 };
static Settings g_own;   /* game thread */
static int g_old_file;   /* mods\more-stratagem-slots.ini was there at the start: its settings were copied */
#define SETTINGS_NAME "more-stratagem-slots.ini"
#define SETTINGS_FOLDER L"hariyomari"

static void ClampSettings(Settings* s)
{
    s->slots = Clamp(s->slots, GAME_SLOTS, MAX_SLOTS);
    s->collapse_rows = Clamp(s->collapse_rows, 2, MAX_SLOTS / PER_ROW);
    if (s->key_prev == 0 || s->key_prev > 254) s->key_prev = kDefaults.key_prev;
    if (s->key_next == 0 || s->key_next > 254) s->key_next = kDefaults.key_next;
    /* the menu's key: not Esc (it closes the menu), a mouse button nor a modifier on its own */
    uint32_t m = s->menu_key;
    if (m == 0 || m > 254 || m == VK_ESCAPE || m == VK_LBUTTON || m == VK_RBUTTON || m == VK_MBUTTON || m == VK_XBUTTON1 ||
        m == VK_XBUTTON2 || m == VK_SHIFT || m == VK_CONTROL || m == VK_MENU || (m >= VK_LSHIFT && m <= VK_RMENU) ||
        m == VK_LWIN || m == VK_RWIN)
    {
        s->menu_key = kDefaults.menu_key;
        s->menu_mods = kDefaults.menu_mods;
    }
    s->menu_mods &= KEYMOD_CTRL | KEYMOD_SHIFT | KEYMOD_ALT;
}

static int KeyEnd(char ch) { return ch == 0 || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '#'; }

/* A key as the file gives it: one letter or digit, F1 to F24, Plus or Minus (the main keyboard's, or the numpad's), or
 * a virtual-key code of two digits or more. 0: none. */
static uint32_t ParseKey(const char* v)
{
    if (_strnicmp(v, "plus", 4) == 0 && KeyEnd(v[4])) return VK_OEM_PLUS;
    if (_strnicmp(v, "minus", 5) == 0 && KeyEnd(v[5])) return VK_OEM_MINUS;
    int end1 = KeyEnd(v[1]);
    if (((*v >= 'A' && *v <= 'Z') || (*v >= 'a' && *v <= 'z') || (*v >= '0' && *v <= '9')) && end1)
        return (uint32_t)(*v >= 'a' && *v <= 'z' ? *v - 'a' + 'A' : *v);
    uint32_t code = 0;
    if ((*v == 'F' || *v == 'f') && v[1] >= '1' && v[1] <= '9')
    {
        for (v++; *v >= '0' && *v <= '9' && code < 100; v++) code = code * 10 + (uint32_t)(*v - '0');
        return code >= 1 && code <= 24 ? VK_F1 + code - 1 : 0;
    }
    for (; *v >= '0' && *v <= '9' && code < 256; v++) code = code * 10 + (uint32_t)(*v - '0');
    return code < 255 ? code : 0;
}

/* The menu's keys as the file gives them: Ctrl+, Shift+ and Alt+ (any order and case) in front of a key as ParseKey
 * reads it; "Ctrl++" is Ctrl+Plus. 1 read. */
static int ParseCombo(const char* v, uint32_t* key, uint32_t* mods)
{
    char text[40];
    size_t n = 0;
    while (!KeyEnd(v[n]) && n < sizeof text - 1) n++;
    memcpy(text, v, n);
    text[n] = 0;
    uint32_t m = 0;
    char* part = text;
    for (;;)
    {
        char* plus = strchr(part, '+');
        if (plus == NULL) break;
        if (plus == part) /* "+" itself: the Plus key (the last part) */
            break;
        *plus = 0;
        if (_stricmp(part, "ctrl") == 0 || _stricmp(part, "control") == 0) m |= KEYMOD_CTRL;
        else if (_stricmp(part, "shift") == 0) m |= KEYMOD_SHIFT;
        else if (_stricmp(part, "alt") == 0) m |= KEYMOD_ALT;
        else return 0;
        part = plus + 1;
    }
    uint32_t k = strcmp(part, "+") == 0 ? VK_OEM_PLUS : strcmp(part, "-") == 0 ? VK_OEM_MINUS : ParseKey(part);
    if (k == 0) return 0;
    *key = k;
    *mods = m;
    return 1;
}

/* The old file's path: beside the mod and not in its folder (the folder's files are what co-op compares, a zip install
 * has no folder a player can edit, and an update replaces the folder). The mod's folder is mods\<folder>, or deeper for
 * a zip (mods\.unpacked\<zip>). */
static int OldSettingsPath(char* path, size_t size, wchar_t* wide, int wide_count)
{
    const char* folder = hf->mod_folder(self);
    if (folder == NULL || strlen(folder) + sizeof SETTINGS_NAME + 2 > size) return 0;
    strcpy(path, folder);
    char* mods = NULL;
    for (char* p = path; *p; p++)
    {
        if (*p == '/') *p = '\\';
        if (*p == '\\' && _strnicmp(p + 1, "mods", 4) == 0 && (p[5] == '\\' || p[5] == '/')) mods = p;
    }
    if (mods != NULL) mods[5] = 0; /* the last "\mods\" in the path: keep "...\mods" */
    else
    {
        char* slash = strrchr(path, '\\');
        if (slash == NULL) return 0;
        *slash = 0; /* the folder's parent */
    }
    strcat(path, "\\" SETTINGS_NAME);
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, wide_count) != 0;
}

/* The new file's path, and its folder (made when missing when `make` is set). */
static int SettingsPath(wchar_t* path, DWORD count, int make)
{
    wchar_t local[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || n + 64 >= count) return 0;
    wsprintfW(path, L"%s\\" SETTINGS_FOLDER, local);
    if (make) CreateDirectoryW(path, NULL);
    lstrcatW(path, L"\\more-stratagem-slots.ini");
    return 1;
}

/* A settings file's text, at most size - 1 bytes: 1 read, 0 not (*missing set when it is not there). */
static int ReadText(const wchar_t* path, char* text, DWORD size, int* missing)
{
    *missing = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        DWORD error = GetLastError();
        *missing = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        if (!*missing) hf->log(self, "a settings file could not be opened (error %lu)", error);
        return 0;
    }
    DWORD got = 0;
    BOOL ok = ReadFile(file, text, size - 1, &got, NULL);
    CloseHandle(file);
    if (!ok) return 0;
    text[got] = 0;
    return 1;
}

/* Reads `name = value` lines into s. `where` names the file in the log. (A "kept" line from an earlier test build is
 * not read.) */
static void ParseSettings(char* text, Settings* s, const char* where)
{
    int old_hold = 0, old_per_row = 0;
    for (char* line = text; line != NULL && *line;)
    {
        char* end = strchr(line, '\n');
        if (end != NULL) *end = 0;
        while (*line == ' ' || *line == '\t') line++;
        char* eq = strchr(line, '=');
        if (*line != '#' && *line != ';' && eq != NULL)
        {
            char* key_end = eq;
            while (key_end > line && (key_end[-1] == ' ' || key_end[-1] == '\t')) key_end--;
            size_t key_len = (size_t)(key_end - line);
            const char* v = eq + 1;
            while (*v == ' ' || *v == '\t') v++;
            /* page keys: one letter or digit (its key), or a virtual-key code of two digits or more */
            int is_prev = key_len == 9 && memcmp(line, "page_prev", 9) == 0;
            int is_next = key_len == 9 && memcmp(line, "page_next", 9) == 0;
            int is_menu = key_len == 8 && memcmp(line, "menu_key", 8) == 0;
            int is_wheel = key_len == 10 && memcmp(line, "page_wheel", 10) == 0;
            int is_lock = key_len == 9 && memcmp(line, "page_lock", 9) == 0;
            int is_added = key_len == 10 && memcmp(line, "page_added", 10) == 0;
            int is_rearm = key_len == 10 && memcmp(line, "page_rearm", 10) == 0;
            int is_invert = key_len == 17 && memcmp(line, "page_wheel_invert", 17) == 0;
            int is_fold = key_len == 8 && memcmp(line, "collapse", 8) == 0;
            int is_animate = key_len == 16 && memcmp(line, "collapse_animate", 16) == 0;
            /* (page_hold, 0.1's setting with on as its default, is not read any more: every file made then has it on,
             * and the pages no longer need it) */
            if (key_len == 9 && memcmp(line, "page_hold", 9) == 0) old_hold = 1;
            /* (per_row, a setting until 0.3.0, neither: the rows are of four, as the game's own) */
            if (key_len == 7 && memcmp(line, "per_row", 7) == 0) old_per_row = 1;
            if (is_prev || is_next)
            {
                uint32_t code = ParseKey(v);
                if (code != 0) *(is_prev ? &s->key_prev : &s->key_next) = code;
            }
            else if (is_menu)
            {
                uint32_t key = 0, mods = 0;
                if (ParseCombo(v, &key, &mods)) s->menu_key = key, s->menu_mods = mods;
            }
            else if (is_wheel || is_lock || is_added || is_rearm || is_invert || is_fold || is_animate)
            {
                *(is_wheel ? &s->wheel : is_lock ? &s->page_lock : is_added ? &s->page_added : is_rearm ? &s->page_rearm :
                  is_fold ? &s->collapse : is_animate ? &s->collapse_animate : &s->wheel_invert) =
                    !(_strnicmp(v, "off", 3) == 0 || _strnicmp(v, "no", 2) == 0 || _strnicmp(v, "false", 5) == 0 || *v == '0');
            }
            else
            {
                uint32_t value = 0;
                int digits = 0;
                for (; *v >= '0' && *v <= '9'; v++)
                {
                    value = value * 10 + (uint32_t)(*v - '0');
                    digits = 1;
                    if (value > 1000) break;
                }
                if (digits && key_len == 5 && memcmp(line, "slots", 5) == 0) s->slots = value;
                else if (digits && key_len == 13 && memcmp(line, "collapse_rows", 13) == 0) s->collapse_rows = value;
            }
        }
        line = end != NULL ? end + 1 : NULL;
    }
    hf->log(self, "read %s: slots = %u, collapse_rows = %u (before limits), collapse %s, collapse_animate %s, page keys "
            "0x%02X / 0x%02X, menu_key 0x%02X (modifiers %u), page_wheel %s, page_wheel_invert %s, page_lock %s, "
            "page_added %s, "
            "page_rearm %s", where, s->slots, s->collapse_rows, s->collapse ? "on" : "off",
            s->collapse_animate ? "on" : "off", s->key_prev, s->key_next, s->menu_key, s->menu_mods,
            s->wheel ? "on" : "off", s->wheel_invert ? "on" : "off", s->page_lock ? "on" : "off",
            s->page_added ? "on" : "off", s->page_rearm ? "on" : "off");
    if (old_hold)
        hf->log(self, "page_hold in %s is not a setting any more and was not read: pages change at any time now. "
                "page_lock = on brings the old behaviour back", where);
    if (old_per_row)
        hf->log(self, "per_row in %s is not a setting any more and was not read: the rows are of four", where);
}

/* A key as the file writes it: the letter or digit, F1 to F24, Plus or Minus, or the virtual-key code. */
static void KeyText(uint32_t key, char* out)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) { out[0] = (char)key; out[1] = 0; }
    else if (key == VK_OEM_PLUS || key == VK_ADD) lstrcpyA(out, "Plus");
    else if (key == VK_OEM_MINUS || key == VK_SUBTRACT) lstrcpyA(out, "Minus");
    else if (key >= VK_F1 && key <= VK_F24) wsprintfA(out, "F%u", key - VK_F1 + 1);
    else wsprintfA(out, "%u", key);
}

/* Writes the settings file from g_own (a temporary file first, then put in its place): 1 written. */
static int WriteSettings(void)
{
    wchar_t path[MAX_PATH + 64], temp[MAX_PATH + 72];
    if (!SettingsPath(path, MAX_PATH + 64, 1)) return 0;
    char text[4096], prev[12], next[12], key[12], menu[40];
    KeyText(g_own.key_prev, prev);
    KeyText(g_own.key_next, next);
    KeyText(g_own.menu_key, key);
    uint32_t mods = g_own.menu_mods;
    wsprintfA(menu, "%s%s%s%s", (mods & KEYMOD_CTRL) ? "Ctrl+" : "", (mods & KEYMOD_SHIFT) ? "Shift+" : "",
              (mods & KEYMOD_ALT) ? "Alt+" : "", key);
    const Settings* s = &g_own;
    int n = snprintf(text, sizeof text,
        "# More Stratagem Slots\r\n"
        "\r\n"
        "%s"
        "\r\n"
        "# Stratagem slots in the loadout, 4 to 20. Those that don't fit in the game's stratagem list are split into pages.\r\n"
        "# With 4 the loadout screen stays the game's default, leaving only the paging for what other mods add.\r\n"
        "# In co-op everyone has the host's number of slots.\r\n"
        "slots = %u\r\n"
        "\r\n"
        "# Loadout screen: a loadout of collapse_rows rows of four or more (2 to 5) shows its first row, and a bar that\r\n"
        "# shows and hides the others. With collapse off, every row always shows. With collapse_animate off, the rows\r\n"
        "# show and hide at once.\r\n"
        "collapse = %s\r\n"
        "collapse_rows = %u\r\n"
        "collapse_animate = %s\r\n"
        "\r\n"
        "# Keys for the previous and next page, while the stratagem list is open: a letter, a digit, or a Windows\r\n"
        "# virtual-key code.\r\n"
        "page_prev = %s\r\n"
        "page_next = %s\r\n"
        "\r\n"
        "# The mouse wheel switches pages too: wheel up is the next page, or the previous one with page_wheel_invert on.\r\n"
        "page_wheel = %s\r\n"
        "page_wheel_invert = %s\r\n"
        "\r\n"
        "# Pages, each on or off:\r\n"
        "# page_lock: no switching while a stratagem is in your hand or being called in. In co-op the host's is used.\r\n"
        "# page_added: stratagems that other mods add during a mission go after your pages, not on every page.\r\n"
        "# page_rearm: Eagle Rearm shows on every page once an Eagle has spent a use, not only on pages with an Eagle.\r\n"
        "page_lock = %s\r\n"
        "page_added = %s\r\n"
        "page_rearm = %s\r\n"
        "\r\n"
        "# The keys that open and close the settings menu, a key as for the page keys, F1 to F24, Plus or Minus,\r\n"
        "# with Ctrl+, Shift+ or Alt+ in front if you like (Ctrl+Plus, Ctrl+Shift+M, F7).\r\n"
        "menu_key = %s\r\n",
        g_old_file ? "#\r\n"
                     "# This file was autogenerated from the more-stratagem-slots.ini file in your HellForge mods folder.\r\n" : "",
        s->slots, s->collapse ? "on" : "off", s->collapse_rows, s->collapse_animate ? "on" : "off", prev, next,
        s->wheel ? "on" : "off", s->wheel_invert ? "on" : "off", s->page_lock ? "on" : "off",
        s->page_added ? "on" : "off", s->page_rearm ? "on" : "off", menu);
    if (n <= 0 || n >= (int)sizeof text) return 0;
    wsprintfW(temp, L"%s.tmp", path);
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        LOG_ONCE(LOG_SETTINGS, "the settings file could not be written (error %lu)", GetLastError());
        return 0;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, text, (DWORD)n, &written, NULL) && written == (DWORD)n;
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok)
    {
        LOG_ONCE(LOG_SETTINGS, "the settings file could not be written (error %lu)", GetLastError());
        DeleteFileW(temp);
        return 0;
    }
    return 1;
}

/* At the start: the defaults, then the settings file, then the old file over it when it is there (and the new file
 * written from them, with a note that says so). A missing settings file is written with the defaults. */
static void LoadSettings(void)
{
    static char text[4096]; /* (not on the stack: init runs on HellForge's thread) */
    g_own = kDefaults;
    g_old_file = 0;
    wchar_t path[MAX_PATH + 64];
    int missing = 1, have_path = SettingsPath(path, MAX_PATH + 64, 0);
    if (!have_path) hf->log(self, "no %%LOCALAPPDATA%% for the settings file; it is neither read nor written");
    else if (ReadText(path, text, sizeof text, &missing))
        ParseSettings(text, &g_own, "the settings file (hariyomari\\" SETTINGS_NAME " in the game's AppData)");
    char old_path[1024];
    wchar_t old_wide[1024];
    int old_missing = 1;
    if (OldSettingsPath(old_path, sizeof old_path, old_wide, 1024) && ReadText(old_wide, text, sizeof text, &old_missing))
    {
        g_old_file = 1;
        ParseSettings(text, &g_own, old_path);
        hf->log(self, "%s is still there: its settings are copied into the settings file at every start, until it is "
                "deleted", old_path);
    }
    ClampSettings(&g_own);
    if (have_path && (g_old_file || missing))
    {
        if (WriteSettings())
            hf->log(self, "settings file %s (hariyomari\\" SETTINGS_NAME " in the game's AppData; userdata\\"
                    "environment\\Local in the HellForge folder)", g_old_file ? "written from the old file's settings" :
                    "written with the defaults");
    }
}

