/* the engine addon API, version 1.3 (the engine 0.13.5 and later; 1.2: 0.12.1 and later; 1.0 and 1.1: 0.10.0 and later). See
 * docs/ADDONS.md. By NaVAWU (github.com/NaVAWU), pull request #30. 1.2, spawning through the engine: Kyuhl
 * (github.com/Kyuhl), pull request #102. 1.3: the Workshop (OBM_ADDON_MANIFEST, get_workshop_info, open_workshop_page,
 * OBM_EVENT_ADDON_UPDATE_READY), and drawing on the screen: HUD widgets the player places, with rectangles, boxes,
 * lines, shapes, text in eight fonts or your own, and pictures from files or pixels (hud_create, draw_*, texture_*); and
 * hotkeys the player can rebind in Settings > Hotkeys, reading keys, typed text, the pad and the mouse, and keeping input
 * from the game while your own screen is open (register_hotkey, key_state, pad_state, mouse_state, input_capture); and
 * events: the game's (player spawned or died, vehicles, wanted level, missions, saves) and named events with JSON
 * between addons, ViceHook plugins and Lua mods (emit_event, subscribe_named, json_get); and an ecosystem: addons that
 * need other addons (OBM_ADDON_REQUIRES: started in order, held back with the reason when something is missing),
 * and services, functions one addon offers and others call (publish, call, publish_interface, get_interface).
 * An addon exports obm_api_info and obm_api_init (required) and obm_api_shutdown (optional).
 * Everything runs on the engine's UI fiber: return quickly and never wait. Use post_job for work that must wait. */
#ifndef OBM_ADDON_H
#define OBM_ADDON_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The API table only grows within a major version; check api->size before using newer fields. */
#define OBM_ADDON_ABI_MAJOR 1u
#define OBM_ADDON_ABI_MINOR 3u

#if defined(_WIN32)
#define OBM_CALL __cdecl
#define OBM_EXPORT __declspec(dllexport)
#else
#define OBM_CALL
#define OBM_EXPORT
#endif

/* Return codes. Zero is success. */
enum {
    OBM_OK = 0,
    OBM_ERROR = 1,  /* something failed; see ViceHook.log */
    OBM_BAD_ARG = 2,  /* null or out-of-range argument */
    OBM_BAD_HANDLE = 3,  /* the handle isn't yours or is gone */
    OBM_QUEUE_FULL = 4,  /* too many pending jobs; try later */
    OBM_UNSUPPORTED_ABI = 5,  /* built for an ABI the engine doesn't support */
    OBM_DUPLICATE_ID = 6,  /* another addon already uses this id */
    OBM_LIMIT = 7,  /* a size or count limit was reached */
    OBM_NOT_ACTIVE = 8,  /* the addon is off, faulted or going away */
    OBM_NOT_IN_JOB = 9,  /* (ABI 1.2) the call must be made from inside one of your own post_job jobs */
    OBM_NOT_FOUND = 10   /* (ABI 1.3) no such service or addon (or it isn't running) */
};

/* Why obm_api_init is being called (api->init_reason). */
enum {
    OBM_INIT_FIRST_START = 0,
    OBM_INIT_OBM_RELOAD = 1,   /* reserved: not sent yet */
    OBM_INIT_OWNERSHIP_CHANGE = 2,  /* reserved: not sent yet */
    OBM_INIT_REENABLED = 3,         /* the user switched the addon (or all addons) back on */
    OBM_INIT_DEPENDENCY = 4         /* (ABI 1.3) started again: an addon it requires stopped and is back */
};

/* Item badges for item_set_badge. */
enum { OBM_BADGE_NONE = 0, OBM_BADGE_EXP = 1, OBM_BADGE_NA = 2 };

/* Levels for log. */
enum { OBM_LOG_INFO = 0, OBM_LOG_WARNING = 1, OBM_LOG_ERROR = 2 };

/* Text limits (fixed): longer text is cut. The MAX_MENUS, MAX_ITEMS_PER_MENU and MAX_SUBSCRIPTIONS values are the defaults of
 * limits the user can change in Addon Settings > Limits; a call over a limit returns 0 and a line is logged once. */
enum {
    OBM_MAX_ID = 64,
    OBM_MAX_LABEL = 96,
    OBM_MAX_DESCRIPTION = 512,
    OBM_MAX_OPTION = 96,
    OBM_MAX_OPTIONS = 128,
    OBM_MAX_MENUS = 32,
    OBM_MAX_ITEMS_PER_MENU = 128,
    OBM_MAX_TEXT = 128
};

/* Events (ABI 1.1). Advisory: an addon is told, and cannot cancel or change anything. Delivered on the UI fiber. */
enum {
    OBM_EVENT_MENU_OPENED = 1,
    OBM_EVENT_MENU_CLOSED = 2,
    OBM_EVENT_ENTITY_SPAWNED = 3,        /* data: ObmEntitySpawnedV1, for a ped or vehicle the engine created */
    OBM_EVENT_PLAYER_MODEL_CHANGED = 4,  /* data: ObmModelChangedV1 */
    OBM_EVENT_EFFECTS_OFF = 5,           /* "Turn Everything Off" was pressed: switch off what your addon applies */
    OBM_EVENT_DATA_RELOADED = 6,         /* "Reload Data Files" finished (vehicle, ped, bookmark and location lists) */
    OBM_EVENT_TELEPORTED = 7,            /* data: ObmTeleportedV1, after the engine moved the player to a place and landed */
    OBM_EVENT_CLEAN_MODE_CHANGED = 8,    /* data: ObmCleanModeV1 */
    OBM_EVENT_ADDON_UPDATE_READY = 9,    /* (ABI 1.3) data: ObmAddonUpdateV1: the Workshop put a new version of an addon in
                                                 place; it starts at the next plugin reload. Check the id: it may be another's */
    /* (ABI 1.3) The game's own: the engine watches for them while an addon subscribes (any ViceHook; the saves need ViceHook's
     * autosaveRunning, 0.9.1 and later). They come at the next frame after the game did it. */
    OBM_EVENT_PLAYER_SPAWNED = 10,       /* data: ObmPlayerEventV1: a new player ped (a model change, Jason / Lucia), or alive again */
    OBM_EVENT_PLAYER_DIED = 11,          /* data: ObmPlayerEventV1 */
    OBM_EVENT_VEHICLE_ENTERED = 12,      /* data: ObmVehicleEventV1: the vehicle the player got into */
    OBM_EVENT_VEHICLE_EXITED = 13,       /* data: ObmVehicleEventV1: the one they left (entity 0 if the engine didn't see them get in) */
    OBM_EVENT_WANTED_CHANGED = 14,       /* data: ObmWantedEventV1: stars now and before */
    OBM_EVENT_MISSION_STARTED = 15,      /* a story mission began: game build 1.0.2.1 and ViceHook 0.14.1 or later only. While
                                                 anyone subscribes, ViceHook searches the game's scripts for it (a short hitch
                                                 every few seconds): subscribe only while you need it */
    OBM_EVENT_MISSION_ENDED = 16,        /* ... and ended, passed or not (the same) */
    OBM_EVENT_SAVE_STARTED = 17,         /* the free-roam autosave began (not a save from the pause menu): save your own data */
    OBM_EVENT_SAVE_DONE = 18,            /* ... and finished */
    /* (ABI 1.3) A named event with JSON, from another addon (emit_event), or from another ViceHook plugin or Lua mod
     * (ViceHook's event bus, 0.14.1 and later). data: ObmNamedEventV1. subscribe_named picks names; subscribe(OBM_EVENT_NAMED) is
     * every name. */
    OBM_EVENT_NAMED = 19,
    /* (ABI 1.3) The ecosystem: other addons and their services coming and going. What goes away is told at once, before
     * the engine does anything else (drop what you kept of it: get_interface's pointer); what comes is told on the next frame. */
    OBM_EVENT_ADDON_STARTED = 20,        /* data: ObmAddonEventV1: another addon started (its init is done: its services are there) */
    OBM_EVENT_ADDON_STOPPED = 21,        /* data: ObmAddonEventV1: another addon stopped (its services are gone), with why */
    OBM_EVENT_SERVICE_ADDED = 22,        /* data: ObmServiceEventV1: a service of another addon can be called now */
    OBM_EVENT_SERVICE_REMOVED = 23       /* data: ObmServiceEventV1: ... and can't any more */
};
/* OBM_ENTITY_OBJECT (ABI 1.2) is for model_kind and spawn_object only: OBM_EVENT_ENTITY_SPAWNED is never sent for an object. */
enum { OBM_ENTITY_PED = 0, OBM_ENTITY_VEHICLE = 1, OBM_ENTITY_OBJECT = 2 };
enum { OBM_MAX_SUBSCRIPTIONS = 32 };

typedef struct ObmEventV1 {
    uint32_t size;       /* sizeof(ObmEventV1) */
    uint32_t type;       /* OBM_EVENT_* */
    double time;         /* seconds, the clock the engine uses */
    const void* data;    /* the event's struct, or null; valid only during the callback */
    uint32_t data_size;
} ObmEventV1;

typedef struct ObmEntitySpawnedV1 {
    uint32_t kind;       /* OBM_ENTITY_* */
    uint64_t model;      /* the 64-bit model key */
    uint64_t entity[2];  /* the game's 16-byte entity reference; check it still exists before using it later */
} ObmEntitySpawnedV1;

typedef struct ObmModelChangedV1 {
    uint64_t old_model, new_model;
} ObmModelChangedV1;

/* (ABI 1.3) OBM_EVENT_ADDON_UPDATE_READY's data: which addon, and the version now in place. Save what you need to:
 * the plugin reload that starts the new version stops this one (your obm_api_shutdown runs first). */
typedef struct ObmAddonUpdateV1 {
    char id[64 + 1];
    char version[32 + 1];
} ObmAddonUpdateV1;

/* (ABI 1.3) get_workshop_info's answer about your addon. */
enum {
    OBM_WORKSHOP_INSTALLED = 1,         /* the Workshop installed this addon (not copied in by hand) */
    OBM_WORKSHOP_LISTED = 2,            /* the Workshop's catalog lists it */
    OBM_WORKSHOP_UPDATE_AVAILABLE = 4,  /* a newer version is on the Workshop */
    OBM_WORKSHOP_UPDATE_STAGED = 8,     /* a newer version is in place: it starts at the next plugin reload */
    OBM_WORKSHOP_REVOKED = 16           /* the version installed was taken off the Workshop */
};
typedef struct ObmWorkshopInfoV1 {
    uint32_t size;                   /* set it to sizeof(ObmWorkshopInfoV1) before the call */
    uint32_t flags;                  /* OBM_WORKSHOP_* */
    char installed_version[32 + 1];  /* what the Workshop installed ("" if it didn't) */
    char latest_version[32 + 1];     /* the latest on the Workshop ("" if it isn't listed, or the list hasn't loaded) */
} ObmWorkshopInfoV1;

/* (ABI 1.3) A static description of your addon that tools can read from the .asi file without running it (kws inspect),
 * and that the engine checks against obm_api_info. Put this once in one
 * source file, at file scope, with the same id and version obm_api_info gives:
 *     OBM_ADDON_MANIFEST("io.github.you.hello", "Hello", "1.0.0", 0);
 * The last argument is the oldest addon API minor version the addon needs (as abi_minor in obm_api_info). */
typedef struct ObmAddonManifestV1 {
    uint32_t magic;                  /* OBM_MANIFEST_MAGIC */
    uint32_t size;                   /* sizeof(ObmAddonManifestV1) */
    uint32_t abi_major, abi_minor;
    char id[64 + 1];
    char name[96 + 1];
    char version[32 + 1];
} ObmAddonManifestV1;
#define OBM_MANIFEST_MAGIC 0x314D414Bu /* "KAM1" */
#ifdef __cplusplus
#define OBM_MANIFEST_LINKAGE extern "C" OBM_EXPORT
#else
#define OBM_MANIFEST_LINKAGE OBM_EXPORT
#endif
#define OBM_ADDON_MANIFEST(id, name, version, abi_minor_)                                                           \
    OBM_MANIFEST_LINKAGE const ObmAddonManifestV1 obm_api_manifest = {                                  \
        OBM_MANIFEST_MAGIC, sizeof(ObmAddonManifestV1), OBM_ADDON_ABI_MAJOR, (abi_minor_), id, name, version}

typedef struct ObmTeleportedV1 {
    float x, y, z;       /* where the player was put */
    uint32_t water;      /* 1: on a water surface */
} ObmTeleportedV1;

typedef struct ObmCleanModeV1 {
    uint32_t on;         /* 1: clean recording mode is on: the engine draws nothing */
} ObmCleanModeV1;

/* (ABI 1.3) OBM_EVENT_PLAYER_SPAWNED and _PLAYER_DIED: the player's ped and its model. */
typedef struct ObmPlayerEventV1 {
    uint64_t ped[2];     /* the game's 16-byte entity reference */
    uint64_t model;      /* its 64-bit model key */
} ObmPlayerEventV1;

/* (ABI 1.3) OBM_EVENT_VEHICLE_ENTERED and _VEHICLE_EXITED. */
typedef struct ObmVehicleEventV1 {
    uint64_t vehicle[2]; /* the game's 16-byte entity reference (exited: it may be gone already) */
    uint64_t model;      /* its model key (0 if not known) */
    uint32_t driver;     /* entered: 1 in the driver's seat; exited: 1 if they were the driver */
} ObmVehicleEventV1;

/* (ABI 1.3) OBM_EVENT_WANTED_CHANGED. */
typedef struct ObmWantedEventV1 {
    int32_t level;       /* stars now, 0 to 6 */
    int32_t was;         /* stars before */
} ObmWantedEventV1;

/* (ABI 1.3) OBM_EVENT_NAMED: every string is UTF-8, NUL-terminated, valid only during the callback (copy what you
 * keep). json_get reads values out of the JSON. */
typedef struct ObmNamedEventV1 {
    const char* name;    /* "multiplayer.player_joined" */
    const char* json;    /* its JSON text, as sent ("null" when it had none) */
    uint32_t json_length;
    const char* sender;  /* the addon id that sent it, or "" for another ViceHook plugin or a Lua mod */
} ObmNamedEventV1;

/* (ABI 1.3) OBM_EVENT_ADDON_STARTED and _ADDON_STOPPED: which addon. */
enum {
    OBM_STOPPED_OFF = 0,      /* the player switched it off (or all addons), or the Workshop removed it */
    OBM_STOPPED_FAULTED = 1,  /* switched off after too many faults */
    OBM_STOPPED_WAITING = 2,  /* an addon it requires stopped: it starts again when that one is back */
    OBM_STOPPED_GONE = 3      /* its .asi was unloaded, or it called unregister_addon */
};
typedef struct ObmAddonEventV1 {
    char id[64 + 1];
    char name[96 + 1];
    char version[32 + 1];
    uint32_t reason;               /* ADDON_STOPPED: OBM_STOPPED_*; ADDON_STARTED: 0 */
} ObmAddonEventV1;

/* (ABI 1.3) OBM_EVENT_SERVICE_ADDED and _SERVICE_REMOVED. */
enum { OBM_SERVICE_FUNCTION = 1, OBM_SERVICE_INTERFACE = 2 };
typedef struct ObmServiceEventV1 {
    char name[128 + 1];            /* "multiplayer.send" */
    char provider[64 + 1];         /* the addon id that published it */
    uint32_t kind;                 /* OBM_SERVICE_* */
} ObmServiceEventV1;

/* ---- Services and dependencies (ABI 1.3) ---------------------------------------------------------------------------
 * Needing another addon: say so once, at file scope, beside OBM_ADDON_MANIFEST (tools and the Workshop read it from
 * the .asi file; the engine reads it before your init):
 *     OBM_ADDON_REQUIRES("io.github.you.multiplayer >= 1.2", "? io.github.you.voice", "! io.github.x.oldchat");
 * One string each: an addon id, then any versions it must match: >= 1.2, > 1.2, <= 2.0, < 2, = 1.4.1, ^1.2 (1.2 or later
 * before 2.0; ^0.3: 0.3.x), several all at once (">= 1.2 < 2"), none: any version. Versions compare part by part
 * (1.10 after 1.9); 1.2.0-beta comes before 1.2.0. A leading "?" makes it optional: if it's installed, you start after
 * it, else without it. A leading "!" means you can't run beside it (with a version: only beside those versions). The id
 * "engine" is the engine itself ("engine >= 0.13.5"). At most OBM_MAX_REQUIRES lines, each under OBM_MAX_REQUIRE.
 * the engine starts what you need first, and holds you back (Waiting) while something you need isn't installed, is switched
 * off, too old or waiting itself, saying why in Settings > Advanced > Addon Settings and the log, with a link to the
 * Workshop page of one it lists; you start the moment you can. When something you need stops, you stop first (your
 * obm_api_shutdown runs while it still works) and start again when it's back (init_reason OBM_INIT_DEPENDENCY).
 * At the end (a plugin reload) addons stop in the reverse order they started. */
enum { OBM_MAX_REQUIRE = 128, OBM_MAX_REQUIRES = 32 };
#define OBM_ADDON_REQUIRES(...)                                                                                     \
    OBM_MANIFEST_LINKAGE const char obm_api_requires[][OBM_MAX_REQUIRE] = {__VA_ARGS__, ""}

/* A call to one of your services: every string UTF-8, valid only during the call. */
typedef struct ObmCallV1 {
    uint32_t size;                 /* sizeof(ObmCallV1) */
    const char* name;              /* the service called: "multiplayer.send" */
    const char* json;              /* its arguments, valid JSON ("null" when none): json_get reads them */
    uint32_t json_length;
    const char* caller;            /* the calling addon's id, or "" for a ViceHook plugin or Lua mod (engine.call) */
} ObmCallV1;
/* Your service: return OBM_OK, a OBM_* error, or a code of your own of 100 or more; call_reply sends JSON back. */
typedef int32_t(OBM_CALL* ObmServiceFn)(void* user, const ObmCallV1* call);

/* What service_info says about a service. */
typedef struct ObmServiceInfoV1 {
    uint32_t size;                 /* set it to sizeof(ObmServiceInfoV1) */
    uint32_t kind;                 /* OBM_SERVICE_* */
    char provider[64 + 1];         /* the addon id that published it */
    char version[32 + 1];          /* that addon's version */
} ObmServiceInfoV1;

/* What addon_info says about an addon. */
enum { OBM_ADDON_RUNNING = 1, OBM_ADDON_WAITING = 2, OBM_ADDON_OFF = 3, OBM_ADDON_FAILED = 4 };
typedef struct ObmAddonStatusV1 {
    uint32_t size;                 /* set it to sizeof(ObmAddonStatusV1) */
    uint32_t state;                /* OBM_ADDON_*: FAILED is faulted, or its init failed */
    char name[96 + 1];
    char version[32 + 1];
} ObmAddonStatusV1;

/* (ABI 1.3) json_get's answer: what is at the path (NONE: nothing there, or the text isn't JSON). */
enum {
    OBM_JSON_NONE = -1, OBM_JSON_NULL = 0, OBM_JSON_BOOL = 1, OBM_JSON_NUMBER = 2,
    OBM_JSON_STRING = 3, OBM_JSON_ARRAY = 4, OBM_JSON_OBJECT = 5
};

enum { OBM_DATA_VEHICLE = 0, OBM_DATA_PED = 1, OBM_DATA_SCENARIO = 2 };

enum { OBM_STATE_MENU_OPEN = 1, OBM_STATE_CLEAN_MODE = 2, OBM_STATE_HIDDEN_FROM_CAPTURE = 4 };

typedef void(OBM_CALL* ObmEventFn)(void* user, const ObmEventV1* event);

/* ---- Drawing and HUD widgets (ABI 1.3) ----------------------------------------------------------------------------------
 * Everything an addon draws on the screen is in a HUD widget: a box of its own that the player can show, hide, move,
 * resize and fade in Settings > HUD Widgets, and that the engine hides in clean recording mode. You give it a size and a
 * draw function; the engine calls draw (as often as you ask) and you draw into the box with the draw_* calls, in UNITS:
 * one unit is one pixel of a 1080-pixel-tall window at 100% size, origin the box's top left, x right, y down. The engine
 * scales and places the drawing, so a widget looks the same at any resolution, wherever the player puts it.
 * Colours are 0xRRGGBBAA (alpha FF opaque, 00 invisible). Between two draws the engine keeps showing your last drawing, so
 * a widget that draws 10 times a second (redraw_hz 10) costs a tenth of one that draws every frame. */
typedef uint32_t ObmHud;      /* a widget; 0 is none */
typedef uint32_t ObmTexture;  /* a picture; 0 is none */
typedef uint32_t ObmFont;     /* OBM_FONT_*, or one font_load gave */

/* Where a widget keeps to: the point of the window its matching point sits on (BOTTOM_RIGHT: its bottom right corner
 * at the window's bottom right corner, then moved by x, y). */
enum {
    OBM_ANCHOR_TOP_LEFT = 0, OBM_ANCHOR_TOP = 1, OBM_ANCHOR_TOP_RIGHT = 2,
    OBM_ANCHOR_LEFT = 3, OBM_ANCHOR_CENTER = 4, OBM_ANCHOR_RIGHT = 5,
    OBM_ANCHOR_BOTTOM_LEFT = 6, OBM_ANCHOR_BOTTOM = 7, OBM_ANCHOR_BOTTOM_RIGHT = 8
};

/* ObmHudDescV1.flags */
enum {
    OBM_HUD_FULLSCREEN = 1,      /* the whole window, never moved or resized (markers over the world): width and height
                                         are ignored, the frame says the window's size in units */
    OBM_HUD_OFF_BY_DEFAULT = 2,  /* hidden until the player turns it on in Settings > HUD Widgets */
    OBM_HUD_HIDE_IN_MENU = 4,    /* hidden while the engine's menu is open (the player can change it) */
    OBM_HUD_ON_DEMAND = 8        /* draw is called only after hud_redraw, and when the player changes its size: a still
                                         picture that costs nothing between changes */
};

/* ObmHudFrameV1.flags */
enum {
    OBM_FRAME_EDITING = 1,    /* the player has this widget's settings open: draw what it looks like even if there's
                                      nothing to show now (a speedometer on foot), so they can place it */
    OBM_FRAME_MENU_OPEN = 2,  /* the engine's menu is open */
    OBM_FRAME_RECORDING = 4   /* clean recording mode is on (the player chose to show this widget in recordings) */
};

typedef struct ObmHudFrameV1 {
    uint32_t size;         /* sizeof(ObmHudFrameV1) */
    ObmHud hud;
    uint32_t flags;        /* OBM_FRAME_* */
    float width, height;   /* your box in units (a FULLSCREEN widget: the whole window, height 1080) */
    float scale;           /* window pixels per unit now (the player's size included): 1 unit = scale pixels */
    float window_width, window_height;  /* the game window, pixels */
    double time;           /* the engine's clock, seconds */
    double dt;             /* seconds since this widget last drew */
} ObmHudFrameV1;

/* Draw the widget: only here do the draw_* calls draw (anywhere else they do nothing). Return quickly. */
typedef void(OBM_CALL* ObmHudDrawFn)(void* user, const ObmHudFrameV1* frame);

typedef struct ObmHudDescV1 {
    uint32_t size;            /* sizeof(ObmHudDescV1) */
    const char* id;           /* yours alone among your widgets, [A-Za-z0-9._-], at most 64: the player's layout is saved
                                 under it, so don't change it */
    const char* name;         /* shown in Settings > HUD Widgets ("Speedometer") */
    const char* description;  /* one line about it, or NULL */
    float width, height;      /* the box, units (a speedometer: 260 x 120) */
    uint32_t anchor;          /* OBM_ANCHOR_*: where it starts (another value: the top left, logged) */
    float x, y;               /* how far it is moved from there, units: + right, + down (BOTTOM_RIGHT, -40, -40) */
    float scale;              /* its size at first: 1 (or 0) is 100% */
    float redraw_hz;          /* draws a second: 0 every frame, 30 smooth, 10 for numbers, ignored with ON_DEMAND */
    uint32_t flags;           /* OBM_HUD_* */
    ObmHudDrawFn draw;
    void* user;
} ObmHudDescV1;

/* What hud_get_info says about one of your widgets. */
typedef struct ObmHudInfoV1 {
    uint32_t size;            /* set it to sizeof(ObmHudInfoV1) */
    uint32_t enabled;         /* the player's switch is on */
    uint32_t on_screen;       /* it was drawn on the last frame */
    float x, y, width, height;  /* where it is on the window, in fractions of the window (0..1) */
    float scale, opacity;     /* the player's size (1 = 100%) and opacity (0..1) */
} ObmHudInfoV1;

/* Text: draw_text's flags, and ObmTextStyleV1.flags. One horizontal and one vertical alignment, then any effects. */
enum {
    OBM_TEXT_LEFT = 0, OBM_TEXT_CENTER = 1, OBM_TEXT_RIGHT = 2,  /* x is the text's left edge, middle or right edge */
    OBM_TEXT_TOP = 0,         /* y is the top of the line */
    OBM_TEXT_MIDDLE = 4,      /* y is the middle of the capital letters: centre text in a box with y = box middle */
    OBM_TEXT_BASELINE = 8,    /* y is the line the letters sit on */
    OBM_TEXT_BOTTOM = 12,     /* y is the bottom of the (last) line */
    OBM_TEXT_SHADOW = 16,     /* a soft drop shadow */
    OBM_TEXT_OUTLINE = 32,    /* an outline all round (reads on any background) */
    OBM_TEXT_WRAP = 64,       /* ObmTextStyleV1.max_width: broken into lines that fit */
    OBM_TEXT_ELLIPSIS = 128   /* ObmTextStyleV1.max_width: cut to fit, with "..." */
};

/* Fonts. The first six are Windows' (any language); the two Pricedown ones are the engine's heading font (Latin letters,
 * drawn in their own colours: the colour's alpha still fades them). font_load adds your own. */
enum {
    OBM_FONT_DEFAULT = 0,         /* Segoe UI Semibold: the menu's */
    OBM_FONT_IMPACT = 1,          /* Impact */
    OBM_FONT_CONDENSED = 2,       /* Bahnschrift Bold Condensed: numbers, speedometers */
    OBM_FONT_SEMICONDENSED = 3,   /* Bahnschrift SemiBold SemiCondensed */
    OBM_FONT_LIGHT = 4,           /* Bahnschrift Light */
    OBM_FONT_SERIF = 5,           /* Georgia */
    OBM_FONT_PRICEDOWN = 6,       /* Pricedown, white */
    OBM_FONT_PRICEDOWN_GOLD = 7   /* Pricedown, gold */
};

typedef struct ObmTextStyleV1 {
    uint32_t size;            /* sizeof(ObmTextStyleV1) */
    ObmFont font;            /* OBM_FONT_* or font_load's */
    float font_size;          /* units (24: a menu row's text) */
    uint32_t color;
    uint32_t flags;           /* OBM_TEXT_* */
    float max_width;          /* units, for WRAP and ELLIPSIS (0: no limit) */
    uint32_t max_lines;       /* WRAP: at most this many lines, the last cut with "..." (0: no limit) */
    float line_height;        /* WRAP: line to line, times font_size (0: 1.25) */
    uint32_t effect_color;    /* SHADOW / OUTLINE colour (0: black, as see-through as the text) */
    float effect_size;        /* units: the shadow's offset or the outline's width (0: font_size / 14, at least 1) */
    float letter_spacing;     /* units between letters: Pricedown and font_load fonts */
} ObmTextStyleV1;
/* A style with everything else at its default, for C and C++: ObmTextStyleV1 s = OBM_TEXT_STYLE(32, 0xFFFFFFFF); */
#define OBM_TEXT_STYLE(font_size_, color_) {sizeof(ObmTextStyleV1), OBM_FONT_DEFAULT, (font_size_), (color_), 0, 0, 0, 0, 0, 0, 0}

/* draw_box: a panel in one call. Every field but size may be 0 (nothing of that part). */
typedef struct ObmBoxStyleV1 {
    uint32_t size;            /* sizeof(ObmBoxStyleV1) */
    uint32_t fill;            /* the inside (0: none) */
    uint32_t fill_to;         /* not 0: a gradient from fill to fill_to */
    uint32_t horizontal;      /* the gradient goes left to right (0: top to bottom) */
    float radius;             /* rounded corners, units */
    uint32_t border;          /* the border's colour (0: none) */
    float border_width;       /* units (0 with a border: 1) */
    uint32_t shadow;          /* a soft shadow under the box (0: none) */
    float shadow_size;        /* units it spreads (0 with a shadow: 8) */
    float shadow_x, shadow_y; /* its offset, units */
} ObmBoxStyleV1;

/* ---- Hotkeys and input (ABI 1.3) ---------------------------------------------------------------------------------------
 * register_hotkey: a key (with Ctrl / Alt / Shift if you like) or a pad combo that runs your code. It's listed in the engine's
 * Settings > Hotkeys > Addon Hotkeys, where the player can change it, clear it or put your default back, and it's kept in
 * settings.ini. The engine refuses a key that's already taken (its own hotkeys, Key Bindings, another addon's), so your
 * default never steals one: it starts with no key instead, and the log says so. Reading input: key_state, pad_state and
 * mouse_state, any time on the UI fiber. While your own screen is open, input_capture keeps the keyboard, the pad or the
 * mouse from the game (call it every tick while open), and block_key keeps a single key from it.
 * Keys are Windows virtual-key codes: 'A'..'Z', '0'..'9' and VK_* (VK_F6 = 0x75, VK_SPACE = 0x20). */
typedef uint32_t ObmHotkey;  /* a hotkey; 0 is none */

/* Ctrl, Alt and Shift: ObmHotkeyDescV1.mods, key_modifiers, input_name. */
enum { OBM_MOD_CTRL = 1, OBM_MOD_ALT = 2, OBM_MOD_SHIFT = 4 };

/* Pad buttons: XInput's bits, for every pad the engine reads (Xbox, PlayStation, Switch), plus LT and RT pulled past half
 * way. A pad combo is two of them: the first held, the second pressed (RB + d-pad left opens the engine's menu). */
enum {
    OBM_PAD_UP = 0x0001, OBM_PAD_DOWN = 0x0002, OBM_PAD_LEFT = 0x0004, OBM_PAD_RIGHT = 0x0008,
    OBM_PAD_START = 0x0010, OBM_PAD_BACK = 0x0020, OBM_PAD_L3 = 0x0040, OBM_PAD_R3 = 0x0080,
    OBM_PAD_LB = 0x0100, OBM_PAD_RB = 0x0200, OBM_PAD_LT = 0x0400, OBM_PAD_RT = 0x0800,
    OBM_PAD_A = 0x1000, OBM_PAD_B = 0x2000, OBM_PAD_X = 0x4000, OBM_PAD_Y = 0x8000
};

/* ObmHotkeyDescV1.flags. With neither ON_FOOT nor IN_VEHICLE it works both ways. */
enum {
    OBM_HOTKEY_IN_MENU = 1,         /* also while the engine's menu is open (it doesn't by default: the menu has the keys) */
    OBM_HOTKEY_KEEP_FROM_GAME = 2,  /* its key doesn't reach the game (a combination: while its modifiers are held) */
    OBM_HOTKEY_ON_FOOT = 4,         /* only on foot */
    OBM_HOTKEY_IN_VEHICLE = 8,      /* only in a vehicle */
    OBM_HOTKEY_RELEASE = 16,        /* the callback is told when it's let go too (OBM_HOTKEY_UP) */
    OBM_HOTKEY_REPEAT = 32,         /* held, it runs again, as a held key types (OBM_HOTKEY_REPEATED) */
    OBM_HOTKEY_OFF_BY_DEFAULT = 64  /* starts with no key and no combo until the player picks one; Right on its row
                                            in Settings puts your key and combo on it */
};

/* The hotkey callback's event. */
enum { OBM_HOTKEY_DOWN = 1, OBM_HOTKEY_UP = 2, OBM_HOTKEY_REPEATED = 3 };

typedef void(OBM_CALL* ObmHotkeyFn)(void* user, ObmHotkey hotkey, uint32_t event);

typedef struct ObmHotkeyDescV1 {
    uint32_t size;            /* sizeof(ObmHotkeyDescV1) */
    const char* id;           /* unique in your addon, [A-Za-z0-9._-]: the player's choice is kept under it */
    const char* name;         /* its row in Settings > Hotkeys ("Toggle Radar") */
    const char* description;  /* the row's help line (may be NULL) */
    uint32_t key;             /* the default key, a virtual-key code (0: none) */
    uint32_t mods;            /* ... with these held: OBM_MOD_* (0: the key alone) */
    uint32_t pad;             /* the default pad combo: two OBM_PAD_* (0: none) */
    uint32_t flags;           /* OBM_HOTKEY_* */
    ObmHotkeyFn callback;    /* may be NULL: then read it with hotkey_state */
    void* user;
} ObmHotkeyDescV1;

/* hotkey_get_info: what the player has it on now, and its name to show ("Press F6", "Hold RB, press Left"). */
typedef struct ObmHotkeyInfoV1 {
    uint32_t size;            /* sizeof(ObmHotkeyInfoV1) */
    uint32_t key, mods, pad;  /* 0: none */
    int32_t enabled;          /* your switch (hotkey_set_enabled) */
    char key_text[32];        /* "Ctrl+F6", "" with no key */
    char pad_text[48];        /* "RB + Left" in the labels of the pad in use ("R1 + Left" on a PlayStation pad), "" none */
} ObmHotkeyInfoV1;

/* key_state, hotkey_state, and the pressed / released bits of the pad and mouse. PRESSED and RELEASED are for this frame
 * only; REPEATED: a held key's typing repeat. A press and release within one frame give PRESSED | RELEASED. */
enum { OBM_INPUT_DOWN = 1, OBM_INPUT_PRESSED = 2, OBM_INPUT_RELEASED = 4, OBM_INPUT_REPEATED = 8 };

enum { OBM_PAD_KIND_NONE = 0, OBM_PAD_KIND_XBOX = 1, OBM_PAD_KIND_PLAYSTATION = 2, OBM_PAD_KIND_NINTENDO = 3 };

typedef struct ObmPadStateV1 {
    uint32_t size;            /* sizeof(ObmPadStateV1) */
    uint32_t connected;       /* 1 when a pad is read (and the game's window is in front) */
    uint32_t kind;            /* OBM_PAD_KIND_*: which labels to show (A or Cross) */
    uint32_t in_use;          /* 1 when the player's last press was on the pad: show pad prompts, else key prompts */
    uint32_t buttons;         /* OBM_PAD_* held */
    uint32_t pressed;         /* ... went down this frame */
    uint32_t released;        /* ... came up this frame */
    float left_x, left_y;     /* sticks, -1..1, right and up positive, small movements (the dead zone) read as 0 */
    float right_x, right_y;
    float left_trigger, right_trigger;  /* 0..1 */
} ObmPadStateV1;

enum { OBM_MOUSE_LEFT = 1, OBM_MOUSE_RIGHT = 2, OBM_MOUSE_MIDDLE = 4 };

typedef struct ObmMouseStateV1 {
    uint32_t size;            /* sizeof(ObmMouseStateV1) */
    uint32_t inside;          /* 1: the game's window is in front and the pointer is over it */
    float x, y;               /* the pointer, 0..1 of the window (outside: past those) */
    float dx, dy;             /* how far it moved since the last frame, window pixels */
    uint32_t buttons;         /* OBM_MOUSE_* held */
    uint32_t pressed;         /* ... went down this frame */
    uint32_t released;        /* ... came up this frame */
    float wheel;              /* notches turned this frame, + away from you */
} ObmMouseStateV1;

/* input_capture: what to keep from the game this frame (and a moment after; call it every tick while your screen is
 * open). Returns the OBM_CAPTURE_* bits that took. */
enum {
    OBM_CAPTURE_KEYBOARD = 1,  /* every key. Key Bindings and other addons' hotkeys pause; yours and the engine's work */
    OBM_CAPTURE_PAD = 2,       /* every button, both sticks and the triggers (the camera stays still) */
    OBM_CAPTURE_PAD_NAV = 4,   /* only the d-pad, A and B (the player can still look around and drive) */
    OBM_CAPTURE_MOUSE = 8      /* clicks and the wheel over the game's window (ViceHook 0.12.0 and later) */
};

/* Handles. 0 is invalid. They stop being valid when the engine reloads. */
typedef uint32_t ObmMenu;
typedef uint32_t ObmItem;

typedef void(OBM_CALL* ObmTickFn)(void* user, double dt_seconds);
typedef void(OBM_CALL* ObmActionFn)(void* user);
typedef void(OBM_CALL* ObmToggleFn)(void* user, int32_t value);
typedef void(OBM_CALL* ObmIntFn)(void* user, int32_t value);
typedef void(OBM_CALL* ObmFloatFn)(void* user, float value);

typedef void(OBM_CALL* ObmStringFn)(void* user, const char* value); /* the text the user typed */
/* Writes UTF-8, NUL-terminated, at most capacity bytes. */
typedef void(OBM_CALL* ObmTextFn)(void* user, char* out, uint32_t capacity);
typedef void(OBM_CALL* ObmJobFn)(void* user);

/* Filled in by the addon in obm_api_info. id must be unique: [A-Za-z0-9._-], e.g. "io.github.you.chaos". */
typedef struct ObmAddonInfoV1 {
    uint32_t size;
    uint32_t abi_major;
    uint32_t abi_minor;
    uint32_t flags;
    char id[OBM_MAX_ID + 1];
    char name[OBM_MAX_LABEL + 1];
    char version[32 + 1];
} ObmAddonInfoV1;

/* True when this the engine's table has the field (newer fields are missing on an older the engine). */
#define OBM_API_HAS(api, field) ((api)->size >= offsetof(ObmApiV1, field) + sizeof((api)->field))

/* Pass api->context as the first argument of every call. Callbacks run on the UI fiber and must not wait. */
typedef struct ObmApiV1 {
    uint32_t size;
    uint32_t abi_major;
    uint32_t abi_minor;
    uint32_t init_reason;
    uint32_t engine_major, engine_minor, engine_patch;
    uint32_t game_build;
    const char* engine_version;
    void* context;

    /* Runs fn every frame (one tick per addon; null removes it). */
    int32_t(OBM_CALL* register_tick)(void* ctx, ObmTickFn fn, void* user);

    /* Stop being called now. Don't call this from DllMain: the engine may already be unloaded (Insert reloads every plugin). */
    int32_t(OBM_CALL* unregister_addon)(void* ctx);

    /* Runs fn on the worker fiber, where it may wait. OBM_QUEUE_FULL when too many are pending. */
    int32_t(OBM_CALL* post_job)(void* ctx, const char* label, ObmJobFn fn, void* user);

    /* Your first page is your entry on the Addons page. */
    ObmMenu(OBM_CALL* menu_create)(void* ctx, const char* title);
    int32_t(OBM_CALL* menu_set_visible)(void* ctx, ObmMenu menu, int32_t visible);

    /* Items. The engine keeps each value and calls fn on every change. Each returns 0 on failure. */
    ObmItem(OBM_CALL* add_action)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                        ObmActionFn fn, void* user);
    ObmItem(OBM_CALL* add_toggle)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                        int32_t initial, ObmToggleFn fn, void* user);

    /* fmt: one printf conversion for the number (%d / %i; for add_float %f %g %e), flags, a width and a precision of
     * up to two digits, any text and %% around it ("%d s", "%d%%", "x%.1f"). Anything else shows as %d / %.2f. */
    ObmItem(OBM_CALL* add_int)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                     int32_t initial, int32_t min, int32_t max, int32_t step, const char* fmt,
                                     ObmIntFn fn, void* user);

    ObmItem(OBM_CALL* add_float)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                       float initial, float min, float max, float step, const char* fmt,
                                       ObmFloatFn fn, void* user);
    ObmItem(OBM_CALL* add_list)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                      const char* const* options, uint32_t option_count, int32_t initial,
                                      ObmIntFn fn, void* user);

    ObmItem(OBM_CALL* add_link)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                      ObmMenu target);

    /* Read-only row; fn supplies the right-hand text each time it is drawn, so keep it fast. */
    ObmItem(OBM_CALL* add_info)(void* ctx, ObmMenu menu, const char* label, const char* description,
                                      ObmTextFn fn, void* user);

    /* Change an item after creation. item_remove hides it; handles are never reused. */
    int32_t(OBM_CALL* item_set_label)(void* ctx, ObmItem item, const char* label);
    int32_t(OBM_CALL* item_set_badge)(void* ctx, ObmItem item, int32_t badge);
    int32_t(OBM_CALL* item_set_toggle)(void* ctx, ObmItem item, int32_t value);
    int32_t(OBM_CALL* item_set_int)(void* ctx, ObmItem item, int32_t value);
    int32_t(OBM_CALL* item_set_float)(void* ctx, ObmItem item, float value);
    int32_t(OBM_CALL* item_set_list)(void* ctx, ObmItem item, int32_t index);

    int32_t(OBM_CALL* item_remove)(void* ctx, ObmItem item);

    /* A corner message. log writes to ViceHook.log tagged with your id. */
    void(OBM_CALL* notify)(void* ctx, const char* utf8);
    void(OBM_CALL* log)(void* ctx, int32_t level, const char* utf8);

    /* Events (ABI 1.1): check OBM_API_HAS(api, subscribe) first. Returns a handle (above 0), or 0 on failure. */
    int32_t(OBM_CALL* subscribe)(void* ctx, uint32_t event_type, ObmEventFn fn, void* user);
    int32_t(OBM_CALL* unsubscribe)(void* ctx, int32_t handle);

    /* Dynamic pages (ABI 1.1). menu_clear removes every item of a page at once; their handles stop working. */
    int32_t(OBM_CALL* menu_clear)(void* ctx, ObmMenu menu);
    int32_t(OBM_CALL* item_set_visible)(void* ctx, ObmItem item, int32_t visible);
    int32_t(OBM_CALL* item_set_description)(void* ctx, ObmItem item, const char* description);

    /* Your own folder, mods\the engine\addons\<id>\ (made if missing): UTF-8 with a closing backslash. OBM_LIMIT if too small. */
    int32_t(OBM_CALL* get_data_dir)(void* ctx, char* out, uint32_t capacity);

    /* OBM_STATE_* flags now. An addon that draws its own overlay should draw nothing while CLEAN_MODE is set. */
    uint32_t(OBM_CALL* get_state)(void* ctx);

    /* Data for the engine's lists. kind: OBM_DATA_*. Shown under the category "<your name>: <category>" (category may be
     * NULL: "Other"). For vehicles and peds `name` is the model name and `key` its 64-bit key (0: the engine hashes the name);
     * for scenarios `name` is the label and `key` the hash (0: the engine hashes the label). The same entries can be put in
     * vehicles.txt, peds.txt and scenarios.txt in your data folder. They are removed when your addon stops. */
    int32_t(OBM_CALL* add_data)(void* ctx, int32_t kind, const char* category, const char* name, uint64_t key);

    /* A place for Teleport > Locations. x, y, z are game coordinates (z 0: find the ground). region and district may be NULL;
     * category is shown as "<your name>: <category>". The same can be a locations.txt in your data folder (the engine's
     * format: id|x|y|z|region|district|category|flags|name|area). A themes folder in your data folder adds themes to
     * Settings > Appearance > Accent Color, named "<your name>: <theme name>". */
    int32_t(OBM_CALL* add_location)(void* ctx, const char* name, float x, float y, float z, const char* region, const char* district, const char* category);

    /* A heading on a page: shown as "---- label ----". An empty label gives a plain separator line. */
    ObmItem(OBM_CALL* add_header)(void* ctx, ObmMenu menu, const char* label);

    /* A row that shows `initial` on the right; selecting it opens a text prompt (`prompt`, or the label when NULL) and, once
     * the user confirms, fn(user, text) is called with up to OBM_MAX_TEXT characters. Cancelling does nothing.
     * item_set_text changes the shown text (fn is not called). */
    ObmItem(OBM_CALL* add_text_input)(void* ctx, ObmMenu menu, const char* label, const char* description, const char* prompt,
                                            const char* initial, ObmStringFn fn, void* user);
    int32_t(OBM_CALL* item_set_text)(void* ctx, ObmItem item, const char* text);

    /* Keep the value of a toggle, number, list or text item between sessions (call it right after creating the item).
     * the engine stores it in values.ini in your data folder under "<page title>/<label>", so give saved items a label that is
     * unique on their page and don't rename them. If a value was saved, it replaces the one you created the item with,
     * and your callback is called with it on the next tick (not inside init). The user can turn this off in Addon Settings. */
    int32_t(OBM_CALL* item_set_saved)(void* ctx, ObmItem item, int32_t saved);

    /* Spawning (ABI 1.2, Kyuhl's pull request #102): check OBM_API_HAS(api, spawn_vehicle) first.
     * Creates a vehicle or ped the way the engine's own Vehicle and Ped Spawners do (the model is loaded, made, retried once,
     * released): model_key is the 64-bit model key (model_key() gives it for a name), x, y, z game coordinates, heading in
     * radians (GTA VI's unit; facing heading h, ahead is (-sin h, cos h)). The entity is a mission entity (it doesn't
     * despawn), counts as the engine's (World > Clear Area removes it) and is yours: delete it with delete_spawned.
     * On OBM_OK out_handle gets the game's 16-byte entity reference {a, b}, as in ObmEntitySpawnedV1; on any other
     * result it is zeroed.
     * Only from inside a job you posted with post_job: creating waits frames on the worker fiber, and the call returns
     * once the entity exists (or with OBM_ERROR when the game won't make it). Anywhere else: OBM_NOT_IN_JOB,
     * nothing done. OBM_BAD_ARG: no out_handle, a coordinate that isn't a number, or a key that isn't a model of that
     * kind in this game build. OBM_LIMIT: you already have Max Spawned Entities alive (Addon Settings > Limits).
     * Other addons get OBM_EVENT_ENTITY_SPAWNED for a vehicle or ped; the addon that called is not told (it has the handle). */
    int32_t(OBM_CALL* spawn_vehicle)(void* ctx, uint64_t model_key, float x, float y, float z, float heading, uint64_t out_handle[2]);
    int32_t(OBM_CALL* spawn_ped)(void* ctx, uint64_t model_key, float x, float y, float z, float heading, uint64_t out_handle[2]);
    /* The same for an object (a prop, the create behind Spawn by Hash and the Spooner), placed exactly at x, y, z. */
    int32_t(OBM_CALL* spawn_object)(void* ctx, uint64_t model_key, float x, float y, float z, float heading, uint64_t out_handle[2]);

    /* Deletes an entity your spawn calls made (from anywhere: no job needed). OBM_OK when it is gone (or already was),
     * OBM_BAD_HANDLE when it isn't one of yours, OBM_ERROR when the game kept it. */
    int32_t(OBM_CALL* delete_spawned)(void* ctx, const uint64_t handle[2]);

    /* The 64-bit model key of a model name, as the engine's lists have it ("buffalo", "player_story000_00"); a name its lists
     * don't have is hashed the way the game hashes model names. 0 for an empty or over-long name. From anywhere. */
    uint64_t(OBM_CALL* model_key)(void* ctx, const char* name);

    /* What a model key is: OBM_ENTITY_VEHICLE, _PED or _OBJECT (the engine's lists, else the game), or -1 when this game
     * build has no such model. From anywhere (nothing is loaded). A few ped models are only known to the game once they've
     * been requested: they answer -1 here, and spawn_ped still loads and makes them. */
    int32_t(OBM_CALL* model_kind)(void* ctx, uint64_t model_key);

    /* Where the ped you control stands: out[0..2] x, y, z and out[3] its heading in radians. OBM_ERROR when there is no
     * player ped yet (a loading screen). From anywhere. */
    int32_t(OBM_CALL* get_player_position)(void* ctx, float out[4]);

    /* The Workshop (ABI 1.3): check OBM_API_HAS(api, get_workshop_info) first.
     * get_workshop_info: what the Workshop knows about your addon, found by its .asi's file name (out->size must be set first). OBM_OK with the flags;
     * OBM_ERROR when it has never heard of it (not listed, not installed by it, or the Workshop is off). From anywhere
     * on the UI fiber; nothing is downloaded by the call. */
    int32_t(OBM_CALL* get_workshop_info)(void* ctx, ObmWorkshopInfoV1* out);
    /* Opens the menu on a Workshop item's page: id null or "" for your own, or another id (a theme made for your addon, an
     * addon yours works with). OBM_ERROR when the Workshop doesn't list it; OBM_NOT_ACTIVE when the player hasn't
     * turned the Workshop on (the menu opens on its first page, which asks). */
    int32_t(OBM_CALL* open_workshop_page)(void* ctx, const char* id);

    /* ---- HUD widgets (ABI 1.3): check OBM_API_HAS(api, hud_create) first. See "Drawing and HUD widgets" above. ----
     * hud_create: a widget, shown from the next frame (unless OFF_BY_DEFAULT, or the player turned it off before). 0 on a
     * bad desc (logged), a second widget with the same id, or past Max HUD Widgets (Addon Settings > Limits, 16). It goes
     * when your addon stops. hud_set_visible: your own switch (a speedometer only in a vehicle); the player's is separate,
     * and both must be on. hud_set_size: a new box size (a list that grew). hud_redraw: draw again on the next frame (for
     * ON_DEMAND, or sooner than redraw_hz). hud_get_info: where the player put it, and whether it shows. */
    ObmHud(OBM_CALL* hud_create)(void* ctx, const ObmHudDescV1* desc);
    int32_t(OBM_CALL* hud_remove)(void* ctx, ObmHud hud);
    int32_t(OBM_CALL* hud_set_visible)(void* ctx, ObmHud hud, int32_t visible);
    int32_t(OBM_CALL* hud_set_size)(void* ctx, ObmHud hud, float width, float height);
    int32_t(OBM_CALL* hud_redraw)(void* ctx, ObmHud hud);
    int32_t(OBM_CALL* hud_get_info)(void* ctx, ObmHud hud, ObmHudInfoV1* out);

    /* ---- Drawing (ABI 1.3): only inside your widget's draw function; units and 0xRRGGBBAA colours. Drawn in the order
     * called, later on top. Nothing is clipped to the box unless you clip_begin. ----
     * draw_rect: a filled rectangle. draw_box: a panel (ObmBoxStyleV1: fill, gradient, rounded corners, border, shadow). */
    void(OBM_CALL* draw_rect)(void* ctx, float x, float y, float w, float h, uint32_t color);
    void(OBM_CALL* draw_box)(void* ctx, float x, float y, float w, float h, const ObmBoxStyleV1* style);
    /* A straight, smooth line `width` units wide (0: the thinnest), flat ends. draw_lines: a line through `count` points
     * (xy: x0, y0, x1, y1...), with round joins; closed 1 joins the last point to the first. */
    void(OBM_CALL* draw_line)(void* ctx, float x0, float y0, float x1, float y1, float width, uint32_t color);
    void(OBM_CALL* draw_lines)(void* ctx, const float* xy, uint32_t count, float width, uint32_t color, int32_t closed);
    /* A filled shape of 3 to 64 points (xy pairs); one that crosses itself fills even-odd. */
    void(OBM_CALL* draw_poly)(void* ctx, const float* xy, uint32_t count, uint32_t color);
    /* A circle round cx, cy: filled when width is 0, else a ring `width` units wide (inside the radius). */
    void(OBM_CALL* draw_circle)(void* ctx, float cx, float cy, float radius, float width, uint32_t color);
    /* Part of a ring (a gauge): from start_deg to end_deg, degrees clockwise from 12 o'clock (-120 to 120: a speedometer's
     * dial). width 0: a filled slice (a pie chart). */
    void(OBM_CALL* draw_arc)(void* ctx, float cx, float cy, float radius, float width, float start_deg, float end_deg, uint32_t color);
    /* Text at x, y (flags: OBM_TEXT_*, alignment and effects) in the default font; draw_text_ex with a full style. */
    void(OBM_CALL* draw_text)(void* ctx, float x, float y, const char* utf8, float font_size, uint32_t color, uint32_t flags);
    void(OBM_CALL* draw_text_ex)(void* ctx, float x, float y, const char* utf8, const ObmTextStyleV1* style);
    /* How wide (returned) and tall (*out_height, may be NULL) text is in that style, units: WRAP and max_width included.
     * Anywhere, not only in draw. Windows' fonts other than the default are measured closely, not exactly. */
    float(OBM_CALL* measure_text)(void* ctx, const char* utf8, const ObmTextStyleV1* style, float* out_height);
    /* A picture stretched over x, y, w, h. w or h 0 (or below) keeps its shape from the other; both 0: its own size, one
     * unit a pixel. opacity 0..1. draw_image_glow adds its light to what's under it (a glow, a light): color tints it,
     * and alpha 0x80 adds it as it is (0xFF about twice); not inside clip_begin. */
    void(OBM_CALL* draw_image)(void* ctx, ObmTexture texture, float x, float y, float w, float h, float opacity);
    void(OBM_CALL* draw_image_glow)(void* ctx, ObmTexture texture, float x, float y, float w, float h, uint32_t color);
    /* What is drawn until clip_end shows only inside x, y, w, h (radius: rounded; w = h = 2 * radius: a circle, for a round
     * minimap). The edge is soft (a few pixels). Clips nest; one left open ends with the draw. */
    void(OBM_CALL* clip_begin)(void* ctx, float x, float y, float w, float h, float radius);
    void(OBM_CALL* clip_end)(void* ctx);
    /* Where a point of the game world is in your box, units (in draw only). OBM_ERROR when it's behind the camera or
     * off the screen. Use a FULLSCREEN widget to mark things in the world. */
    int32_t(OBM_CALL* world_to_screen)(void* ctx, const float world[3], float out_xy[2]);

    /* ---- Pictures and fonts (ABI 1.3); anywhere on the UI fiber. They go when your addon stops. ----
     * texture_load: a PNG, JPEG, BMP, GIF or TIFF file; a relative path is in your data folder. 0 if there's no such
     * file (or past Max Textures, Addon Settings > Limits). Decoded when first drawn. texture_create: a picture from
     * pixels, width * height of 0xRRGGBBAA, row after row from the top (copied; at most 4096 a side). texture_update:
     * new pixels for one texture_create made (any size): a live picture, such as a minimap you draw yourself. */
    ObmTexture(OBM_CALL* texture_load)(void* ctx, const char* path);
    ObmTexture(OBM_CALL* texture_create)(void* ctx, uint32_t width, uint32_t height, const uint32_t* rgba);
    int32_t(OBM_CALL* texture_update)(void* ctx, ObmTexture texture, uint32_t width, uint32_t height, const uint32_t* rgba);
    /* Its size in pixels (out[0] width, out[1] height). OBM_ERROR when a file's size can't be read (TIFF). */
    int32_t(OBM_CALL* texture_size)(void* ctx, ObmTexture texture, uint32_t out[2]);
    int32_t(OBM_CALL* texture_release)(void* ctx, ObmTexture texture);
    /* A font of pictures: a folder (relative: in your data folder) with metrics.txt and one PNG per character, as
     * the engine's own Pricedown (the engine\pricedown, made by tools\make_pricedown_glyphs.py). Glyphs are drawn in their
     * own colours. 0 when the folder has no usable font. */
    ObmFont(OBM_CALL* font_load)(void* ctx, const char* folder);

    /* ---- Hotkeys (ABI 1.3); on the UI fiber. They go when your addon stops. ----
     * register_hotkey: listed in Settings > Hotkeys > Addon Hotkeys from now on. 0 on a bad id or no name (logged), a
     * second hotkey with the same id, or past Max Hotkeys (Addon Settings > Limits, 32). A default key or combo that
     * can't be one (taken, a mouse button, a pad combo that isn't two buttons) is left off, and logged. The callback runs on the UI fiber when its key
     * or combo is pressed (not while the player types in a text box or picks a key, nor in Spooner Mode). hotkey_state:
     * OBM_INPUT_* for it this frame, the same rules: poll it in your tick instead of a callback if you like.
     * hotkey_set_enabled: your own switch (0: it does nothing, and its key stays its own). hotkey_get_info: its key and
     * combo now, and their names. add_hotkey_row: a row on one of your pages that shows the hotkey and changes it (the
     * same as its row in Settings > Hotkeys). */
    ObmHotkey(OBM_CALL* register_hotkey)(void* ctx, const ObmHotkeyDescV1* desc);
    int32_t(OBM_CALL* hotkey_remove)(void* ctx, ObmHotkey hotkey);
    uint32_t(OBM_CALL* hotkey_state)(void* ctx, ObmHotkey hotkey);
    int32_t(OBM_CALL* hotkey_set_enabled)(void* ctx, ObmHotkey hotkey, int32_t enabled);
    int32_t(OBM_CALL* hotkey_get_info)(void* ctx, ObmHotkey hotkey, ObmHotkeyInfoV1* out);
    ObmItem(OBM_CALL* add_hotkey_row)(void* ctx, ObmMenu menu, ObmHotkey hotkey);

    /* ---- Reading input (ABI 1.3); any time on the UI fiber, this frame's state. Nothing reads as held or pressed while
     * the engine's own text box is open (the keys are its), or while the game's window isn't in front. ----
     * key_state: OBM_INPUT_* for one virtual-key code (VK_LBUTTON, VK_RBUTTON and VK_MBUTTON: the mouse's). With the
     * menu open its keys move the menu as well: use OBM_STATE_MENU_OPEN (get_state) to leave them alone then.
     * key_modifiers: OBM_MOD_* held now. text_typed: the characters typed since the last frame, UTF-8, in the
     * player's keyboard layout (Shift, AltGr), NUL-terminated in at most capacity bytes; returns the length (0: none).
     * Backspace, Enter and the arrows type nothing: read them with key_state. It starts collecting at your first call. */
    uint32_t(OBM_CALL* key_state)(void* ctx, uint32_t vk);
    uint32_t(OBM_CALL* key_modifiers)(void* ctx);
    uint32_t(OBM_CALL* text_typed)(void* ctx, char* out, uint32_t capacity);
    /* The pad (OBM_ERROR with connected 0 when there is none) and the mouse (OBM_ERROR with inside 0 while the
     * game's window isn't in front). Under larp, Vodka and SHADDER the game holds the pointer still in the middle for
     * looking around (their cursor lock, F6, lets it go): x and y then stay put; buttons and wheel still work. */
    int32_t(OBM_CALL* pad_state)(void* ctx, ObmPadStateV1* out);
    int32_t(OBM_CALL* mouse_state)(void* ctx, ObmMouseStateV1* out);
    /* Where the mouse pointer is in one of your widgets, units (out_xy may be NULL): 1 over it, 0 not (out_xy still
     * set, past its edges), -1 when the widget isn't on the screen or there's no pointer. For clickable widgets. */
    int32_t(OBM_CALL* mouse_in_hud)(void* ctx, ObmHud hud, float out_xy[2]);
    /* A name to show for a key, a combination, a pad combo or one pad button ("Ctrl+F6", "RB + Left", "Cross"): key and
     * mods, or pad, or both ("F6 / RB + Left"). Returns its length; out gets it NUL-terminated, cut to capacity. */
    uint32_t(OBM_CALL* input_name)(void* ctx, uint32_t key, uint32_t mods, uint32_t pad, char* out, uint32_t capacity);

    /* ---- Keeping input from the game (ABI 1.3): for this frame and a moment after, so call it every tick while it should
     * hold (while your own screen is open) and simply stop when it closes. ----
     * input_capture: OBM_CAPTURE_*; returns those that took (MOUSE needs ViceHook 0.12.0; with no per-key filter in
     * this setup KEYBOARD still takes, through ViceHook). block_key: one key, the rest still reach the game; OBM_ERROR
     * when this setup can't keep a single key from the game. */
    uint32_t(OBM_CALL* input_capture)(void* ctx, uint32_t what);
    int32_t(OBM_CALL* block_key)(void* ctx, uint32_t vk);

    /* ---- Named events (ABI 1.3): addons, ViceHook plugins and Lua mods talking to each other ----
     * emit_event: sends NAME with JSON (NULL or "": null) to every addon that subscribed to it, delivered on the next
     * frame on the UI fiber (never back to you, never inside this call), and on ViceHook's event bus, where other
     * plugins and Lua mods hear it (vh.on in Lua). NAME: 1 to 128 of A-Z a-z 0-9 _ : . - ; start it with your addon's
     * name ("multiplayer.player_joined"). The JSON must be valid, at most 32 KiB. The game's event names (player_died,
     * ...), ViceMenu's (menu_opened, mod_loaded, ...) and engine.* are taken. OBM_BAD_ARG for a bad name or
     * JSON, OBM_QUEUE_FULL when too many wait. subscribe_named: a name, "prefix*" (every name that starts so:
     * "multiplayer.*") or "*" (every one); unsubscribe drops it. The engine sends its own events on to the bus too, as
     * engine.menu_opened, engine.teleported ({"x","y","z","water"}) and so on (docs/ADDONS.md), for plugins and mods. */
    int32_t(OBM_CALL* emit_event)(void* ctx, const char* name, const char* json);
    int32_t(OBM_CALL* subscribe_named)(void* ctx, const char* name, ObmEventFn fn, void* user);
    /* JSON for C: json_get finds the value at PATH in JSON and returns its OBM_JSON_* kind; out gets it as text
     * (a string unescaped, a number as "12" or "0.5", true / false / null, an array or object as compact JSON), cut to
     * capacity at a whole character. PATH: members by name and array items by number, joined with dots
     * ("players.0.name", "pos.x"; "" is the whole value); a last "#" gives a count ("players.#": how many players; of a
     * string, its bytes). JSON nested more than 64 levels deep isn't read (NONE).
     * json_quote writes TEXT as a JSON string with its quotes ("Jo \"Jay\""), for building JSON with snprintf; it
     * returns the whole length (more than capacity - 1: out was too small and is cut). Anywhere, any time. */
    int32_t(OBM_CALL* json_get)(void* ctx, const char* json, const char* path, char* out, uint32_t capacity);
    uint32_t(OBM_CALL* json_quote)(void* ctx, const char* text, char* out, uint32_t capacity);

    /* ---- Services (ABI 1.3): functions one addon offers and others call. See "Services and dependencies" above. ----
     * publish: NAME (as an event name: 1 to 128 of A-Z a-z 0-9 _ : . - ; start it with your addon's name,
     * "multiplayer.send") can be called from now until you unpublish it or stop. OBM_DUPLICATE_ID when another addon
     * (or you) has it, OBM_BAD_ARG for a bad name or engine.*, OBM_LIMIT past Max Services (Addon Settings >
     * Limits, 64). unpublish: takes away a service or interface of yours (OBM_NOT_FOUND: you have none of that name).
     * call: runs the service now, in your call, and returns its result: OBM_NOT_FOUND when no running addon has
     * it, OBM_BAD_ARG for JSON that isn't JSON (JSON NULL or "": null), OBM_ERROR when the service faulted (its
     * addon is blamed, not you), OBM_LIMIT past 16 calls inside each other. *reply (may be NULL) gets the JSON the
     * service sent back ("null" if none or on an error), valid until you call again or this callback returns: copy what you
     * keep. From anywhere on the game's thread, a job too. Arguments and replies: at most 1 MiB. The built-in
     * engine.addons, engine.services and engine.version list what's there.
     * call_reply: inside your service, the JSON to send back (the last one counts). OBM_BAD_ARG for JSON that isn't,
     * OBM_BAD_HANDLE outside that call. */
    int32_t(OBM_CALL* publish)(void* ctx, const char* name, ObmServiceFn fn, void* user);
    int32_t(OBM_CALL* unpublish)(void* ctx, const char* name);
    int32_t(OBM_CALL* call)(void* ctx, const char* name, const char* json, const char** reply);
    int32_t(OBM_CALL* call_reply)(void* ctx, const ObmCallV1* call, const char* json);
    /* Interfaces, for speed: publish_interface offers a pointer under NAME, usually a struct of your functions that your
     * own header describes (start it with a uint32_t size, and only add to its end, as ObmApiV1 does). get_interface
     * returns it, or NULL. Calls through it go straight to the other addon: no JSON, no checks, its faults are yours. Keep
     * the pointer only while you require its addon (OBM_ADDON_REQUIRES: you stop before it does), or drop it on
     * OBM_EVENT_SERVICE_REMOVED / _ADDON_STOPPED, which come at once; else get it again each time (it's quick). */
    int32_t(OBM_CALL* publish_interface)(void* ctx, const char* name, const void* table);
    const void*(OBM_CALL* get_interface)(void* ctx, const char* name);
    /* service_info: who offers NAME (out->size set first): OBM_OK, or OBM_NOT_FOUND. */
    int32_t(OBM_CALL* service_info)(void* ctx, const char* name, ObmServiceInfoV1* out);
    /* has_addon: 1 when an addon matching a requirement line is running ("io.github.you.voice >= 2", "engine >= 0.13.5"),
     * else 0: for an optional dependency. addon_info: an addon's state, name and version (out->size set first):
     * OBM_OK, or OBM_NOT_FOUND when it isn't installed (or the engine hasn't found it yet). */
    int32_t(OBM_CALL* has_addon)(void* ctx, const char* requirement);
    int32_t(OBM_CALL* addon_info)(void* ctx, const char* id, ObmAddonStatusV1* out);
} ObmApiV1;

typedef int32_t(OBM_CALL* ObmAddonInfoFn)(ObmAddonInfoV1* out);
typedef int32_t(OBM_CALL* ObmAddonInitFn)(const ObmApiV1* api);
typedef void(OBM_CALL* ObmAddonShutdownFn)(void);

#ifdef __cplusplus
}
#endif
#endif
