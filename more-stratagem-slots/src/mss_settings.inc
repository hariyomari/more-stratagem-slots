/* ---- settings ---------------------------------------------------------------------------------------------------- */

static uint32_t clamp(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* g_own holds the player's own settings, from the settings file at the start and from the settings menu after.
 * applySettings puts them in force, with slots and page_lock the host's while joined (see "the host's settings").
 * The file is %LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini. HellForge gives the game a %LOCALAPPDATA% of its
 * own that it can write while it runs (userdata\environment\Local in HellForge's folder, or with the sandbox on a copy
 * in the session's folder, copied back when the game closes). The mods folder is read-only for the whole session.
 * Until 0.4.0 the file was mods\more-stratagem-slots.ini, the one a player edits by habit. While it is still there its
 * settings are copied into the new file at every start, and the new file says so at its top. */
typedef struct
{
    uint32_t slots, collapseRows, keyPrev, keyNext, menuKey; /* keys are Windows virtual-key codes */
    uint32_t menuMods; /* KEYMOD_ bits, held with menu_key */
    uint8_t collapse, collapseAnimate, wheel, wheelInvert, page_lock, page_added, pageRearm;
    uint8_t unused; /* always 0, there so the struct has no padding and the menu can memcmp two */
} Settings;
constexpr uint32_t kKeymodCtrl = 1u;
constexpr uint32_t kKeymodShift = 2u;
constexpr uint32_t kKeymodAlt = 4u;
static const Settings kDefaults = { 8, 2, 'Q', 'E', VK_OEM_PLUS, kKeymodCtrl, 1, 1, 1, 0, 0, 1, 1, 0 };
static Settings g_own; /* game thread */
static int g_oldFile;  /* mods\more-stratagem-slots.ini was there at the start and its settings were copied */
#define SETTINGS_NAME "more-stratagem-slots.ini"
#define SETTINGS_FOLDER L"hariyomari"

static void clampSettings(Settings* s)
{
    s->slots = clamp(s->slots, kGameSlots, kMaxSlots);
    s->collapseRows = clamp(s->collapseRows, 2, kMaxSlots / kPerRow);
    if (s->keyPrev == 0 || s->keyPrev > 254) s->keyPrev = kDefaults.keyPrev;
    if (s->keyNext == 0 || s->keyNext > 254) s->keyNext = kDefaults.keyNext;
    /* the menu's key can't be Esc (it closes the menu), a mouse button or a modifier on its own */
    uint32_t m = s->menuKey;
    if (m == 0 || m > 254 || m == VK_ESCAPE || m == VK_LBUTTON || m == VK_RBUTTON || m == VK_MBUTTON || m == VK_XBUTTON1 ||
        m == VK_XBUTTON2 || m == VK_SHIFT || m == VK_CONTROL || m == VK_MENU || (m >= VK_LSHIFT && m <= VK_RMENU) ||
        m == VK_LWIN || m == VK_RWIN)
    {
        s->menuKey = kDefaults.menuKey;
        s->menuMods = kDefaults.menuMods;
    }
    s->menuMods &= kKeymodCtrl | kKeymodShift | kKeymodAlt;
}

static int isKeyEnd(char ch) { return ch == 0 || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '#'; }

/* A key in the file is one letter or digit, F1 to F24, Plus or Minus (main keyboard or numpad), or a virtual-key code
 * of two digits or more. 0 for none. */
static uint32_t parseKey(const char* v)
{
    if (_strnicmp(v, "plus", 4) == 0 && isKeyEnd(v[4])) return VK_OEM_PLUS;
    if (_strnicmp(v, "minus", 5) == 0 && isKeyEnd(v[5])) return VK_OEM_MINUS;
    int end1 = isKeyEnd(v[1]);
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

/* Ctrl+, Shift+ and Alt+ in any order and case, then a key as parseKey reads it. "Ctrl++" is Ctrl+Plus. */
static int parseCombo(const char* v, uint32_t* key, uint32_t* mods)
{
    char text[40];
    size_t n = 0;
    while (!isKeyEnd(v[n]) && n < sizeof text - 1) n++;
    memcpy(text, v, n);
    text[n] = 0;
    uint32_t m = 0;
    char* part = text;
    for (;;)
    {
        char* plus = strchr(part, '+');
        if (plus == NULL) break;
        if (plus == part) /* a "+" on its own is the Plus key, the last part */
            break;
        *plus = 0;
        if (_stricmp(part, "ctrl") == 0 || _stricmp(part, "control") == 0) m |= kKeymodCtrl;
        else if (_stricmp(part, "shift") == 0) m |= kKeymodShift;
        else if (_stricmp(part, "alt") == 0) m |= kKeymodAlt;
        else return 0;
        part = plus + 1;
    }
    uint32_t k = strcmp(part, "+") == 0 ? VK_OEM_PLUS : strcmp(part, "-") == 0 ? VK_OEM_MINUS : parseKey(part);
    if (k == 0) return 0;
    *key = k;
    *mods = m;
    return 1;
}

/* The old file sat beside the mod's folder and not in it, since co-op compares the folder's files, a zip install has no
 * folder a player can edit, and an update replaces the folder. The mod's folder is mods\<folder>, or
 * mods\.unpacked\<zip> for a zip. */
static int oldSettingsPath(char* path, size_t size, wchar_t* wide, int wideCount)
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
    if (mods != NULL) mods[5] = 0; /* cut after the last "\mods" in the path */
    else
    {
        char* slash = strrchr(path, '\\');
        if (slash == NULL) return 0;
        *slash = 0; /* the folder's parent */
    }
    strcat(path, "\\" SETTINGS_NAME);
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, wideCount) != 0;
}

/* Makes the folder too when `make` is set. */
static int settingsPath(wchar_t* path, DWORD count, int make)
{
    wchar_t local[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || n + 64 >= count) return 0;
    wsprintfW(path, L"%s\\" SETTINGS_FOLDER, local);
    if (make) CreateDirectoryW(path, NULL);
    lstrcatW(path, L"\\more-stratagem-slots.ini");
    return 1;
}

/* Reads at most size - 1 bytes. *missing is set when the file isn't there. */
static int readText(const wchar_t* path, char* text, DWORD size, int* missing)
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

/* Reads `name = value` lines into s. `where` names the file in the log. */
static void parseSettings(char* text, Settings* s, const char* where)
{
    int oldHold = 0, oldPerRow = 0;
    for (char* line = text; line != NULL && *line;)
    {
        char* end = strchr(line, '\n');
        if (end != NULL) *end = 0;
        while (*line == ' ' || *line == '\t') line++;
        char* eq = strchr(line, '=');
        if (*line != '#' && *line != ';' && eq != NULL)
        {
            char* keyEnd = eq;
            while (keyEnd > line && (keyEnd[-1] == ' ' || keyEnd[-1] == '\t')) keyEnd--;
            size_t keyLen = (size_t)(keyEnd - line);
            const char* v = eq + 1;
            while (*v == ' ' || *v == '\t') v++;
            int isPrev = keyLen == 9 && memcmp(line, "page_prev", 9) == 0;
            int isNext = keyLen == 9 && memcmp(line, "page_next", 9) == 0;
            int isMenu = keyLen == 8 && memcmp(line, "menu_key", 8) == 0;
            int isWheel = keyLen == 10 && memcmp(line, "page_wheel", 10) == 0;
            int isLock = keyLen == 9 && memcmp(line, "page_lock", 9) == 0;
            int isAdded = keyLen == 10 && memcmp(line, "page_added", 10) == 0;
            int isRearm = keyLen == 10 && memcmp(line, "page_rearm", 10) == 0;
            int isInvert = keyLen == 17 && memcmp(line, "page_wheel_invert", 17) == 0;
            int isFold = keyLen == 8 && memcmp(line, "collapse", 8) == 0;
            int isAnimate = keyLen == 16 && memcmp(line, "collapse_animate", 16) == 0;
            /* page_hold from 0.1 isn't read any more. Every file from then has it on and the pages don't need it. */
            if (keyLen == 9 && memcmp(line, "page_hold", 9) == 0) oldHold = 1;
            /* per_row, a setting until 0.3.0, isn't read either. The rows are of four, like the game's own. */
            if (keyLen == 7 && memcmp(line, "per_row", 7) == 0) oldPerRow = 1;
            if (isPrev || isNext)
            {
                uint32_t code = parseKey(v);
                if (code != 0) *(isPrev ? &s->keyPrev : &s->keyNext) = code;
            }
            else if (isMenu)
            {
                uint32_t key = 0, mods = 0;
                if (parseCombo(v, &key, &mods)) s->menuKey = key, s->menuMods = mods;
            }
            else if (isWheel || isLock || isAdded || isRearm || isInvert || isFold || isAnimate)
            {
                *(isWheel ? &s->wheel : isLock ? &s->page_lock : isAdded ? &s->page_added : isRearm ? &s->pageRearm :
                  isFold ? &s->collapse : isAnimate ? &s->collapseAnimate : &s->wheelInvert) =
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
                if (digits && keyLen == 5 && memcmp(line, "slots", 5) == 0) s->slots = value;
                else if (digits && keyLen == 13 && memcmp(line, "collapse_rows", 13) == 0) s->collapseRows = value;
            }
        }
        line = end != NULL ? end + 1 : NULL;
    }
    hf->log(self, "read %s: slots = %u, collapse_rows = %u (before limits), collapse %s, collapse_animate %s, page keys "
            "0x%02X / 0x%02X, menu_key 0x%02X (modifiers %u), page_wheel %s, page_wheel_invert %s, page_lock %s, "
            "page_added %s, "
            "page_rearm %s", where, s->slots, s->collapseRows, s->collapse ? "on" : "off",
            s->collapseAnimate ? "on" : "off", s->keyPrev, s->keyNext, s->menuKey, s->menuMods,
            s->wheel ? "on" : "off", s->wheelInvert ? "on" : "off", s->page_lock ? "on" : "off",
            s->page_added ? "on" : "off", s->pageRearm ? "on" : "off");
    if (oldHold)
        hf->log(self, "page_hold in %s is not a setting any more and was not read: pages change at any time now. "
                "page_lock = on brings the old behaviour back", where);
    if (oldPerRow)
        hf->log(self, "per_row in %s is not a setting any more and was not read: the rows are of four", where);
}

/* The key as the file writes it, the reverse of parseKey. */
static void keyText(uint32_t key, char* out)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) { out[0] = (char)key; out[1] = 0; }
    else if (key == VK_OEM_PLUS || key == VK_ADD) lstrcpyA(out, "Plus");
    else if (key == VK_OEM_MINUS || key == VK_SUBTRACT) lstrcpyA(out, "Minus");
    else if (key >= VK_F1 && key <= VK_F24) wsprintfA(out, "F%u", key - VK_F1 + 1);
    else wsprintfA(out, "%u", key);
}

/* Writes g_own to a temporary file first, then moves it over the settings file. */
static int writeSettings(void)
{
    wchar_t path[MAX_PATH + 64], temp[MAX_PATH + 72];
    if (!settingsPath(path, MAX_PATH + 64, 1)) return 0;
    char text[4096], prev[12], next[12], key[12], menu[40];
    keyText(g_own.keyPrev, prev);
    keyText(g_own.keyNext, next);
    keyText(g_own.menuKey, key);
    uint32_t mods = g_own.menuMods;
    wsprintfA(menu, "%s%s%s%s", (mods & kKeymodCtrl) ? "Ctrl+" : "", (mods & kKeymodShift) ? "Shift+" : "",
              (mods & kKeymodAlt) ? "Alt+" : "", key);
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
        g_oldFile ? "#\r\n"
                     "# This file was autogenerated from the more-stratagem-slots.ini file in your HellForge mods folder.\r\n" : "",
        s->slots, s->collapse ? "on" : "off", s->collapseRows, s->collapseAnimate ? "on" : "off", prev, next,
        s->wheel ? "on" : "off", s->wheelInvert ? "on" : "off", s->page_lock ? "on" : "off",
        s->page_added ? "on" : "off", s->pageRearm ? "on" : "off", menu);
    if (n <= 0 || n >= (int)sizeof text) return 0;
    wsprintfW(temp, L"%s.tmp", path);
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        LOG_ONCE(kLogSettings, "the settings file could not be written (error %lu)", GetLastError());
        return 0;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, text, (DWORD)n, &written, NULL) && written == (DWORD)n;
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok)
    {
        LOG_ONCE(kLogSettings, "the settings file could not be written (error %lu)", GetLastError());
        DeleteFileW(temp);
        return 0;
    }
    return 1;
}

/* The defaults, then the settings file, then the old file over it when it is there. The settings file is written when
 * the old file was read or it was missing. */
static void loadSettings(void)
{
    static char text[4096]; /* not on the stack, init runs on HellForge's thread */
    g_own = kDefaults;
    g_oldFile = 0;
    wchar_t path[MAX_PATH + 64];
    int missing = 1, havePath = settingsPath(path, MAX_PATH + 64, 0);
    if (!havePath) hf->log(self, "no %%LOCALAPPDATA%% for the settings file; it is neither read nor written");
    else if (readText(path, text, sizeof text, &missing))
        parseSettings(text, &g_own, "the settings file (hariyomari\\" SETTINGS_NAME " in the game's AppData)");
    char oldPath[1024];
    wchar_t oldWide[1024];
    int oldMissing = 1;
    if (oldSettingsPath(oldPath, sizeof oldPath, oldWide, 1024) && readText(oldWide, text, sizeof text, &oldMissing))
    {
        g_oldFile = 1;
        parseSettings(text, &g_own, oldPath);
        hf->log(self, "%s is still there: its settings are copied into the settings file at every start, until it is "
                "deleted", oldPath);
    }
    clampSettings(&g_own);
    if (havePath && (g_oldFile || missing))
    {
        if (writeSettings())
            hf->log(self, "settings file %s (hariyomari\\" SETTINGS_NAME " in the game's AppData; userdata\\"
                    "environment\\Local in the HellForge folder)", g_oldFile ? "written from the old file's settings" :
                    "written with the defaults");
    }
}

