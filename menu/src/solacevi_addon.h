/* solacevi_addon.h - put your mod's pages in the SolaceVI menu. Add-on interface, version 1 (in test builds only, so far).
 *
 * Your mod stays a mod of its own: an .asi file in the mods folder. It hands the menu a list of rows (buttons, switches, sliders,
 * text), and the menu draws them in its own look. When the player uses a row, your mod reads that from the menu in its own loop.
 * The menu never calls your code, so nothing you do can stop or change a page of the menu.
 *
 * In C++ use solace::Link at the end of this file. It finds the menu, waits for it if it loads later, and joins again after a reload.
 * When your .asi is unloaded alone, call leave() in DllMain: if (reason == DLL_PROCESS_DETACH && !reserved). Not when the whole game
 * closes (reserved isn't null then): the menu may be gone already.
 * Everything here is plain C, so other languages can use it too. All texts are UTF-8 and are copied before a call returns.
 * Call it from your script (the function you gave to scriptRegister), never from another thread.
 */
#ifndef SOLACEVI_ADDON_H
#define SOLACEVI_ADDON_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#define SOLACE_ADDON_VERSION 1u

#ifdef _WIN32
#define SOLACE_CALL __cdecl
#else
#define SOLACE_CALL
#endif

/* What a row is. */
enum {
    SOLACE_BUTTON = 1, /* pressing it sends SOLACE_PRESSED */
    SOLACE_SWITCH = 2, /* on or off: number is 0 or 1. Sends SOLACE_CHANGED */
    SOLACE_SLIDER = 3, /* least, most, step; decimals and unit say how it's written. Sends SOLACE_CHANGED */
    SOLACE_CHOICE = 4, /* one of choices ("Short\nMedium\nLong"); number is which, from 0. Sends SOLACE_CHANGED */
    SOLACE_TEXT = 5,   /* opens a box to type in, with value in it. most: how many letters it takes (0: 200). Sends SOLACE_TYPED.
                          Text pasted into the box that has several lines, or is too long for it, is sent whole, as SOLACE_PASTED */
    SOLACE_PASTE = 6,  /* reads what the player copied. Sends SOLACE_PASTED, with no text when there was none. 256 KB at most */
    SOLACE_PAGE = 7,   /* opens another of your pages: id is that page's id */
    SOLACE_INFO = 8    /* words to read, with value at the right */
};

/* SolaceRow.flags */
enum {
    SOLACE_GREY = 1 /* can't be used now: say why in help */
};

typedef struct SolaceAddon {
    uint32_t size;       /* sizeof(SolaceAddon) */
    const char* id;      /* yours alone, small letters, digits and -, and never changed: "outfit-generator" */
    const char* name;    /* "Outfit Generator" */
    const char* version; /* "1.1.0" */
    const char* author;
    const char* help;    /* one line about it */
    const char* icon;    /* an icon of the menu, by name (the list is in the guide), or NULL */
} SolaceAddon;

typedef struct SolaceRow {
    uint32_t size;       /* sizeof(SolaceRow) */
    uint32_t kind;       /* SOLACE_BUTTON ... */
    const char* id;      /* one of a kind on its page. Events name the row by it */
    const char* label;
    const char* help;    /* the line at the bottom of the menu, or NULL */
    const char* value;   /* words at the right (a button, a page, an info), or the text that's in the box now (a text row) */
    const char* group;   /* a title bar over this row, or NULL: it stands under the one before */
    const char* icon;    /* or NULL */
    const char* choices; /* SOLACE_CHOICE */
    const char* right;   /* a second thing the row does, on Right: what the menu's bottom line calls it ("Lock"). Sends SOLACE_RIGHT */
    const char* unit;    /* SOLACE_SLIDER: " cm", "%" */
    int32_t number, least, most, step, decimals; /* decimals 1: 35 is written 3.5 */
    uint32_t flags;      /* SOLACE_GREY */
} SolaceRow;

/* What the player did. */
enum {
    SOLACE_PRESSED = 1,
    SOLACE_CHANGED = 2, /* number: the new value */
    SOLACE_TYPED = 3,   /* text() has it */
    SOLACE_PASTED = 4,  /* text() has it, line breaks and all */
    SOLACE_RIGHT = 5,
    SOLACE_OPENED = 6,  /* one of your pages came on the screen: a good moment to bring it up to date */
    SOLACE_ON = 7,      /* the player switched your add-on on ... */
    SOLACE_OFF = 8      /* ... or off: undo what it does to the game, until SOLACE_ON */
};
typedef struct SolaceEvent {
    uint32_t size; /* sizeof(SolaceEvent) */
    uint32_t what; /* SOLACE_PRESSED ... */
    int32_t number;
    uint32_t text_bytes;
    char page[64], row[64];
} SolaceEvent;

typedef struct SolaceState {
    uint32_t size;         /* sizeof(SolaceState) */
    int32_t on;            /* the player has your add-on switched on */
    int32_t menu_open;
    int32_t shown;         /* one of your pages is on the screen */
    int32_t who;           /* who is played: 1 Jason, 2 Lucia, 0 not known */
    char language[8];      /* "en", "de" ... the menu's */
    char menu_version[24]; /* "2.1.0" */
} SolaceState;

/* What a call answers when it can't: below 0. */
enum {
    SOLACE_BAD = -1,       /* something missing or out of range in what you gave */
    SOLACE_SAME_ID = -2,   /* another add-on with this id is running */
    SOLACE_FULL = -3,      /* over a limit: 24 add-ons, 32 pages each, 200 rows a page */
    SOLACE_NOT_YOURS = -4  /* not joined (any more): join again */
};

/* The menu's side. The table only ever grows: check size before you use something newer than version 1. */
typedef struct SolaceApi {
    uint32_t size, version;
    int32_t(SOLACE_CALL* join)(const SolaceAddon* you);                /* your number, over 0 */
    void(SOLACE_CALL* leave)(int32_t me);
    /* A page as it is from now on: all its rows at once. The first page you give is the one the player opens you with. */
    int32_t(SOLACE_CALL* page)(int32_t me, const char* id, const char* title, const SolaceRow* rows, int32_t count);
    int32_t(SOLACE_CALL* event)(int32_t me, SolaceEvent* out);         /* 1: there was one. Ask every frame, until it says 0 */
    int32_t(SOLACE_CALL* text)(int32_t me, char* out, int32_t cap);    /* the last event's text; its whole length */
    int32_t(SOLACE_CALL* message)(int32_t me, const char* text);       /* a message in the menu's look */
    int32_t(SOLACE_CALL* open)(int32_t me, const char* page);          /* goes to another of your pages, while one of yours is on the screen */
    int32_t(SOLACE_CALL* state)(int32_t me, SolaceState* out);
} SolaceApi;

/* Where the menu and add-ons find each other: a named piece of memory of this one game. api is NULL while no menu runs. */
#define SOLACE_BOARD_NAME L"Local\\SolaceVI.addons.%lu"
typedef struct SolaceBoard {
    const SolaceApi* volatile api;
    uint64_t kept[7]; /* for later: leave it alone */
} SolaceBoard;

static inline SolaceBoard* solace_board(void) {
    static SolaceBoard* board;
    if (!board) {
        wchar_t name[64];
        HANDLE map;
        swprintf(name, 64, SOLACE_BOARD_NAME, (unsigned long)GetCurrentProcessId());
        map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SolaceBoard), name);
        if (map) board = (SolaceBoard*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SolaceBoard));
    }
    return board;
}

#ifdef __cplusplus
#include <string>
#include <vector>

namespace solace {

struct Row : SolaceRow {
    Row(uint32_t kind_, const char* id_, const char* label_, const char* help_ = nullptr) : SolaceRow() { size = sizeof(SolaceRow), kind = kind_, id = id_, label = label_, help = help_; }
    Row& in(const char* title) { return group = title, *this; }
    Row& with(const char* icon_) { return icon = icon_, *this; }
    Row& says(const char* words) { return value = words, *this; }
    Row& alsoRight(const char* words) { return right = words, *this; }
    Row& grey(bool yes = true) { return flags = yes ? flags | SOLACE_GREY : flags & ~uint32_t(SOLACE_GREY), *this; }
    Row& at(int now) { return number = now, *this; }
    Row& range(int from, int to, int by, int decimals_ = 0, const char* unit_ = nullptr) { return least = from, most = to, step = by, decimals = decimals_, unit = unit_, *this; }
    Row& of(const char* choices_) { return choices = choices_, *this; }
    Row& letters(int most_) { return most = most_, *this; }
};

class Link {
public:
    explicit Link(const SolaceAddon& you) : m_you(you) { m_you.size = sizeof m_you; }
    // Every frame. True while the menu has you; joined() is true in the frame it began: give it your pages then.
    bool tick() {
        m_new = false;
        SolaceBoard* const b = solace_board();
        const SolaceApi* const now = b ? b->api : nullptr;
        if (now != m_api) m_api = now, m_me = 0, m_why = 0, m_wait = 0;  // it came, went, or was loaded anew
        if (!m_api || m_api->version < SOLACE_ADDON_VERSION) return false;
        if (m_me > 0 && m_api->state(m_me, &m_state) < 0) m_me = 0;
        if (m_me <= 0 && (!m_why || (m_why != SOLACE_BAD && ++m_wait >= 120))) {  // said no: asked again every 120 frames, as the one in your place may have stopped
            m_wait = 0, m_me = m_api->join(&m_you);
            if (m_me < 0) return m_why = m_me, m_me = 0, false;
            m_why = 0;
            m_new = true, m_state.size = sizeof m_state, m_api->state(m_me, &m_state);
        }
        return m_me > 0;
    }
    bool joined() const { return m_new; }
    int refused() const { return m_why; }              // SOLACE_SAME_ID ..., 0: it wasn't
    bool here() const { return m_me > 0; }
    bool on() const { return m_me > 0 && m_state.on; }
    const SolaceState& state() const { return m_state; }
    int page(const char* id, const char* title, const std::vector<Row>& rows) {
        const std::vector<SolaceRow> plain(rows.begin(), rows.end());
        return m_me > 0 ? m_api->page(m_me, id, title, plain.data(), int32_t(plain.size())) : SOLACE_NOT_YOURS;
    }
    bool event(SolaceEvent* e, std::string* text = nullptr) {
        if (m_me <= 0) return false;
        e->size = sizeof *e;
        if (m_api->event(m_me, e) != 1) return false;
        if (text) {
            text->assign(e->text_bytes + 1, '\0');
            m_api->text(m_me, &(*text)[0], int32_t(text->size())), text->resize(e->text_bytes);
        }
        return true;
    }
    void message(const char* words) { if (m_me > 0) m_api->message(m_me, words); }
    void open(const char* page_) { if (m_me > 0) m_api->open(m_me, page_); }
    void leave() {  // your .asi alone is being unloaded, not the whole game
        SolaceBoard* const b = solace_board();
        if (m_me > 0 && b && b->api == m_api) m_api->leave(m_me);
        m_me = 0;
    }

private:
    SolaceAddon m_you;
    SolaceState m_state = {sizeof(SolaceState), 0, 0, 0, 0, {}, {}};
    const SolaceApi* m_api = nullptr;
    int32_t m_me = 0, m_why = 0;
    int m_wait = 0;
    bool m_new = false;
};
}  // namespace solace
#endif
#endif
