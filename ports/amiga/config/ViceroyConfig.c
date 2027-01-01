/* ViceroyConfig: GadTools front end that writes the settings file of Viceroy,
 * viceroy-amiga.cfg or, on MorphOS, viceroy-morphos.cfg. */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <dos/dostags.h>
#include <graphics/displayinfo.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include <proto/graphics.h>
#include <proto/locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Started from an icon, neither the configurator nor the game it starts opens
 * a console for their messages; started from a Shell they print them there. */
char *__stdiowin = (char *)"NIL:";

#ifdef __MORPHOS__
#define CFG "PROGDIR:viceroy-morphos.cfg"
#else
#define CFG "PROGDIR:viceroy-amiga.cfg"
#endif
#define CFG_NEW CFG ".new"

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *GadToolsBase, *AslBase;
#ifdef __MORPHOS__
struct Library *LocaleBase;
#else
struct LocaleBase *LocaleBase;
#endif

enum { G_ASSETS = 1, G_ASSETS_PICK, G_SCREEN, G_MODE, G_MODE_PICK, G_SIZE, G_AUDIO,
       G_MUSIC, G_MODS, G_MODS_PICK, G_FIELD, G_FONTS,
       G_WINDOWS, G_BACKDROP, G_BACKDROP_PICK, G_PLAY, G_SAVE, G_QUIT, G_COUNT };

static char assets[300] = "PROGDIR:Colonize", mods[300] = "", backdrop[300] = "", modetext[20] = "";
static ULONG modeid = 0;
static UWORD own_screen = 0, size = 0, audio = 0, music = 0, field = 0, fonts = 0, windows = 0;

/* English is built in; the order must match mkcatalogs.py */
enum { MSG_ASSETS, MSG_CHOOSE, MSG_SCREEN, MSG_MODE, MSG_SIZE, MSG_AUDIO, MSG_MUSIC, MSG_MODS,
       MSG_PLAY, MSG_SAVE, MSG_CANCEL, MSG_AUTO, MSG_OWN_MODE, MSG_PC, MSG_AMIGA, MSG_TITLE,
       MSG_NO_DATA, MSG_NO_MODS, MSG_NO_MUSIC, MSG_NO_WRITE,
       MSG_FIELD, MSG_FIELD_ORIGINAL, MSG_FIELD_LARGER, MSG_FIELD_LARGEST,
       MSG_FONTS, MSG_FONTS_ORIGINAL, MSG_FONTS_SMOOTH,
       MSG_WINDOWS, MSG_WINDOWS_ONE, MSG_WINDOWS_WB, MSG_WINDOWS_SCREEN, MSG_BACKDROP, MSG_NO_BACKDROP,
       MSG_MOS_WINDOWS_WB, MSG_MOS_WINDOWS_SCREEN,
       MSG_MOS_BACKDROP, MSG_MOS_NO_BACKDROP,
       MSG_SMALL_MODE,
       MSG_COUNT };

static const char *english[MSG_COUNT] = {
    "Game data", "Choose...", "Screen", "Screen mode", "Picture size", "Sound", "Music",
    "Amiga modules", "Save and play", "Save", "Cancel", "Automatic", "Selected mode",
    "From PC version", "From Amiga version", "Viceroy - settings",
    "There is no VICEROY.PAL in the game data drawer.\nChoose the unpacked COLONIZE drawer.",
    "There are no modules (e.g. Cornwall.MOD) in the Amiga music drawer.",
    "There is no MUSIC drawer with PC music in the game drawer.\nThe game will have no music.",
    "Cannot write the settings file.",
    "Map area", "As original", "Larger", "Largest",
    "Fonts", "Original", "Smooth",
    "Layout", "One window", "Amiga windows on Workbench", "Amiga windows, own screen",
    "Amiga original",
    "There is no Background.pik in the Amiga original drawer.\nThe screen will be plain.",
    "MorphOS windows on Ambient", "MorphOS windows, own screen", "Screen backdrop",
    "There is no Background.pik in the screen backdrop drawer.\nThe screen will be plain.",
    "The selected screen mode is smaller than the picture.\nPart of the picture will not be visible."
};

static struct Catalog *catalog;

static const char *tr(int id)
{
#ifdef __MORPHOS__
    /* MorphOS has Ambient, not Workbench, and is not called an Amiga */
    static const int names[][2] = {
        { MSG_WINDOWS_WB, MSG_MOS_WINDOWS_WB }, { MSG_WINDOWS_SCREEN, MSG_MOS_WINDOWS_SCREEN },
        { MSG_BACKDROP, MSG_MOS_BACKDROP }, { MSG_NO_BACKDROP, MSG_MOS_NO_BACKDROP } };
    unsigned i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (names[i][0] == id) {
            id = names[i][1];
            break;
        }
#endif
    if (!catalog) return english[id];
    return (const char *)GetCatalogStr(catalog, id, (CONST_STRPTR)english[id]);
}

static STRPTR screen_labels[3], music_labels[3];
static STRPTR size_labels[]   = { (STRPTR)"320x200", (STRPTR)"640x400", (STRPTR)"960x600", NULL };
static STRPTR audio_labels[]  = { (STRPTR)"Paula", (STRPTR)"AHI", NULL };
static STRPTR field_labels[4], fonts_labels[3], windows_labels[4];
static const int size_values[] = { 320, 640, 960 }, size_heights[] = { 200, 400, 600 };

static struct Window *win;
static struct Gadget *gad[G_COUNT], *glist;

static void load(void)
{
    char line[400];
    FILE *f = fopen(CFG, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *v = strchr(line, '=');
        line[strcspn(line, "\r\n")] = 0;
        if (!v) continue;
        *v++ = 0;
        if (!strcmp(line, "assets")) snprintf(assets, sizeof(assets), "%s", v);
        else if (!strcmp(line, "mods")) snprintf(mods, sizeof(mods), "%s", v);
        else if (!strcmp(line, "modeid") && *v) { modeid = strtoul(v, NULL, 0); own_screen = modeid != 0; }
        else if (!strcmp(line, "field")) field = atoi(v) == 2 ? 2 : atoi(v) == 1 ? 1 : 0;
        else if (!strcmp(line, "fonts")) fonts = !strcmp(v, "smooth");
        else if (!strcmp(line, "windows")) windows = !strcmp(v, "screen") ? 2 : !strcmp(v, "workbench");
        else if (!strcmp(line, "backdrop")) snprintf(backdrop, sizeof(backdrop), "%s", v);
        else if (!strcmp(line, "size")) size = atoi(v) == 640 ? 1 : atoi(v) == 960 ? 2 : 0;
        else if (!strcmp(line, "audio")) audio = !strcmp(v, "ahi");
        else if (!strcmp(line, "music")) music = !strcmp(v, "amiga");
    }
    fclose(f);
}

static void message(const char *text)
{
    struct EasyStruct es = { sizeof(es), 0, (STRPTR)"Viceroy", (STRPTR)"%s", (STRPTR)"OK" };
    APTR args[1];
    args[0] = (APTR)text;
    EasyRequestArgs(win, &es, NULL, args);
}

static int exists(const char *dir, const char *file)
{
    char path[400];
    BPTR lock;
    snprintf(path, sizeof(path), "%s", dir);
    AddPart((STRPTR)path, (CONST_STRPTR)file, sizeof(path));
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock) UnLock(lock);
    return lock != 0;
}

static void read_strings(void)
{
    snprintf(assets, sizeof(assets), "%s", (char *)((struct StringInfo *)gad[G_ASSETS]->SpecialInfo)->Buffer);
    snprintf(mods, sizeof(mods), "%s", (char *)((struct StringInfo *)gad[G_MODS]->SpecialInfo)->Buffer);
    snprintf(backdrop, sizeof(backdrop), "%s", (char *)((struct StringInfo *)gad[G_BACKDROP]->SpecialInfo)->Buffer);
}

/* the drawer itself, or a WHDLoad installation above the data */
static int has_backdrop(void)
{
    return exists(backdrop, "Background.pik") || exists(backdrop, "Exe/Background.pik") ||
           exists(backdrop, "data/Exe/Background.pik");
}

/* the picture does not fit on a screen of the selected mode */
static int mode_too_small(void)
{
    struct DimensionInfo dims;
    if (!GetDisplayInfoData(NULL, (APTR)&dims, sizeof(dims), DTAG_DIMS, modeid)) return 0;
    return dims.Nominal.MaxX - dims.Nominal.MinX + 1 < size_values[size] ||
           dims.Nominal.MaxY - dims.Nominal.MinY + 1 < size_heights[size];
}

static int save(void)
{
    FILE *f;
    int ok;
    read_strings();
    if (!exists(assets, "VICEROY.PAL")) {
        message(tr(MSG_NO_DATA));
        return 0;
    }
    if (music == 1 && !exists(mods, "Cornwall.MOD")) {
        message(tr(MSG_NO_MODS));
        return 0;
    }
    if (music == 0 && !exists(assets, "MUSIC"))
        message(tr(MSG_NO_MUSIC));
    if (windows == 2 && *backdrop && !has_backdrop())
        message(tr(MSG_NO_BACKDROP));
    /* in windows the game sets the picture size itself */
    if (windows == 0 && own_screen && modeid && mode_too_small())
        message(tr(MSG_SMALL_MODE));
    /* the old settings go only when the new ones are safely on the disk */
    f = fopen(CFG_NEW, "w");
    if (!f) { message(tr(MSG_NO_WRITE)); return 0; }
    fprintf(f, "assets=%s\nsize=%d\naudio=%s\nmusic=%s\nmods=%s\nfield=%d\nfonts=%s\n", assets, size_values[size],
            audio ? "ahi" : "paula", music ? "amiga" : "pc", mods, field,
            fonts ? "smooth" : "original");
    fprintf(f, "windows=%s\nbackdrop=%s\n", windows == 2 ? "screen" : windows ? "workbench" : "", backdrop);
    if (own_screen && modeid) fprintf(f, "modeid=0x%08lx\n", modeid);
    else fprintf(f, "modeid=\n");
    ok = fflush(f) == 0 && !ferror(f);
    if (fclose(f) != 0) ok = 0;
    if (!ok) {
        DeleteFile((CONST_STRPTR)CFG_NEW);
        message(tr(MSG_NO_WRITE));
        return 0;
    }
    /* Rename() does not replace a file; there is none to delete the first time */
    if ((!DeleteFile((CONST_STRPTR)CFG) && IoErr() != ERROR_OBJECT_NOT_FOUND) ||
        !Rename((CONST_STRPTR)CFG_NEW, (CONST_STRPTR)CFG)) {
        message(tr(MSG_NO_WRITE));
        return 0;
    }
    return 1;
}

static void pick_drawer(int id, char *value)
{
    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)win, ASLFR_DrawersOnly, TRUE,
        ASLFR_InitialDrawer, (ULONG)value, ASLFR_SleepWindow, TRUE, TAG_DONE);
    if (!fr) return;
    if (AslRequest(fr, NULL)) {
        snprintf(value, 300, "%s", (char *)fr->fr_Drawer);
        GT_SetGadgetAttrs(gad[id], win, NULL, GTST_String, (ULONG)value, TAG_DONE);
    }
    FreeAslRequest(fr);
}

#ifdef __MORPHOS__
/* The system's SDL2 chooses the audio driver and the screen of the single
 * window: show that, and grey out the choices. */
static void grey_out(void)
{
    static const int unused[] = { G_SCREEN, G_MODE_PICK, G_AUDIO };
    unsigned i;
    for (i = 0; i < sizeof(unused) / sizeof(unused[0]); ++i)
        GT_SetGadgetAttrs(gad[unused[i]], win, NULL, GA_Disabled, TRUE, TAG_DONE);
}
#endif

static void show_mode(void)
{
    if (modeid) snprintf(modetext, sizeof(modetext), "0x%08lx", modeid);
    else snprintf(modetext, sizeof(modetext), "-");
    GT_SetGadgetAttrs(gad[G_MODE], win, NULL, GTTX_Text, (ULONG)modetext, TAG_DONE);
}

static void pick_mode(void)
{
    struct ScreenModeRequester *sr = AllocAslRequestTags(ASL_ScreenModeRequest,
        ASLSM_Window, (ULONG)win, ASLSM_SleepWindow, TRUE,
        ASLSM_InitialDisplayID, modeid, ASLSM_MinDepth, 15, ASLSM_MaxDepth, 32, TAG_DONE);
    if (!sr) return;
    if (AslRequest(sr, NULL)) {
        modeid = sr->sm_DisplayID;
        own_screen = 1;
        GT_SetGadgetAttrs(gad[G_SCREEN], win, NULL, GTCY_Active, 1, TAG_DONE);
        show_mode();
    }
    FreeAslRequest(sr);
}

static struct Gadget *add(struct Gadget *prev, struct NewGadget *ng, ULONG kind, int id,
                          int x, int y, int w, const char *label, struct TagItem *tags)
{
    ng->ng_LeftEdge = x;
    ng->ng_TopEdge = y;
    ng->ng_Width = w;
    ng->ng_GadgetText = (STRPTR)label;
    ng->ng_GadgetID = id;
    ng->ng_Flags = kind == BUTTON_KIND ? PLACETEXT_IN : PLACETEXT_LEFT;
    return gad[id] = CreateGadgetA(kind, prev, ng, tags);
}

static int text_width(struct Screen *scr, const char *s)
{
    return TextLength(&scr->RastPort, (CONST_STRPTR)s, strlen(s));
}

#define TAGS(...) ((struct TagItem[]){ __VA_ARGS__, { TAG_DONE, 0 } })

int main(int argc, char **argv)
{
    struct Screen *scr = NULL;
    APTR vi = NULL;
    struct NewGadget ng = {0};
    struct Gadget *g;
    int rc = 20, done = 0, play = 0, fh, row, top, lx, fx, fw, bw, width, height;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 39);
    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    if (!IntuitionBase || !GadToolsBase || !AslBase || !GfxBase) goto out;
    load();
#ifdef __MORPHOS__
    own_screen = 0;
    audio = 1;
#endif

    /* The language comes from Locale prefs; an argument overrides it */
    LocaleBase = (void *)OpenLibrary((CONST_STRPTR)"locale.library", 38);
    if (LocaleBase)
        catalog = OpenCatalog(NULL, (CONST_STRPTR)"ViceroyConfig.catalog",
                              OC_BuiltInLanguage, (ULONG)"english",
                              argc > 1 ? OC_Language : TAG_IGNORE, (ULONG)(argc > 1 ? argv[1] : NULL),
                              TAG_DONE);
    screen_labels[0] = (STRPTR)tr(MSG_AUTO);
    screen_labels[1] = (STRPTR)tr(MSG_OWN_MODE);
    music_labels[0] = (STRPTR)tr(MSG_PC);
    music_labels[1] = (STRPTR)tr(MSG_AMIGA);
    field_labels[0] = (STRPTR)tr(MSG_FIELD_ORIGINAL);
    field_labels[1] = (STRPTR)tr(MSG_FIELD_LARGER);
    field_labels[2] = (STRPTR)tr(MSG_FIELD_LARGEST);

    fonts_labels[0] = (STRPTR)tr(MSG_FONTS_ORIGINAL);
    fonts_labels[1] = (STRPTR)tr(MSG_FONTS_SMOOTH);
    windows_labels[0] = (STRPTR)tr(MSG_WINDOWS_ONE);
    windows_labels[1] = (STRPTR)tr(MSG_WINDOWS_WB);
    windows_labels[2] = (STRPTR)tr(MSG_WINDOWS_SCREEN);

    scr = LockPubScreen(NULL);
    if (!scr || !(vi = GetVisualInfoA(scr, NULL))) goto out;

    /* size everything from the screen font, and never exceed the screen */
    fh = scr->Font->ta_YSize;
    top = scr->WBorTop + fh + 1 + 4;
    row = (scr->Height - top - scr->WBorBottom - 12) / 12;
    if (row > fh + 10) row = fh + 10;
    lx = scr->WBorLeft + 8;
    ng.ng_TextAttr = scr->Font;
    /* gadgets must be taller than their font: a large one may not fit twelve rows */
    if (row - 2 <= fh) {
        static struct TextAttr topaz = { (STRPTR)"topaz.font", 8, FS_NORMAL, FPF_ROMFONT };
        ng.ng_TextAttr = &topaz;
        if (row > 18) row = 18;
    }
    /* translations differ in length: take the widest of each group */
    fx = bw = fw = 0;
    {
        static const int captions[] = { MSG_ASSETS, MSG_SCREEN, MSG_MODE, MSG_SIZE, MSG_AUDIO, MSG_MUSIC, MSG_MODS, MSG_FIELD, MSG_FONTS, MSG_WINDOWS, MSG_BACKDROP };
        static const int buttons[] = { MSG_CHOOSE, MSG_SAVE, MSG_CANCEL };
        static const int values[] = { MSG_AUTO, MSG_OWN_MODE, MSG_PC, MSG_AMIGA,
                                      MSG_FIELD_ORIGINAL, MSG_FIELD_LARGER, MSG_FIELD_LARGEST,
                                      MSG_FONTS_ORIGINAL, MSG_FONTS_SMOOTH,
                                      MSG_WINDOWS_ONE, MSG_WINDOWS_WB, MSG_WINDOWS_SCREEN };
        int i, w;
        for (i = 0; i < 11; ++i) if ((w = text_width(scr, tr(captions[i]))) > fx) fx = w;
        for (i = 0; i < 3; ++i) if ((w = text_width(scr, tr(buttons[i]))) > bw) bw = w;
        for (i = 0; i < 12; ++i) if ((w = text_width(scr, tr(values[i]))) > fw) fw = w;
    }
    fx += lx + 16;
    bw += 16;
    fw += 80;
    if (fw > scr->Width - fx - bw - 24) fw = scr->Width - fx - bw - 24;
    width = fx + fw + 8 + bw + 8 + scr->WBorRight;
    {
        int need = lx + (text_width(scr, tr(MSG_PLAY)) + 16) + 8 + bw + 8 + bw + 8 + scr->WBorRight;
        if (width < 2 * (lx + text_width(scr, tr(MSG_PLAY)) + 24) + bw) width = 2 * (lx + text_width(scr, tr(MSG_PLAY)) + 24) + bw;
        if (width < need) width = need;
        if (width > scr->Width) width = scr->Width;
    }
    height = top + 12 * row + 4 + scr->WBorBottom;

    ng.ng_VisualInfo = vi;
    ng.ng_Height = row - 2;

    g = CreateContext(&glist);
    g = add(g, &ng, STRING_KIND, G_ASSETS, fx, top, fw, tr(MSG_ASSETS), TAGS({GTST_String, (ULONG)assets}, {GTST_MaxChars, 298}));
    g = add(g, &ng, BUTTON_KIND, G_ASSETS_PICK, fx + fw + 8, top, bw, tr(MSG_CHOOSE), NULL);
    g = add(g, &ng, CYCLE_KIND, G_SCREEN, fx, top + row, fw, tr(MSG_SCREEN), TAGS({GTCY_Labels, (ULONG)screen_labels}, {GTCY_Active, own_screen}));
    g = add(g, &ng, TEXT_KIND, G_MODE, fx, top + 2 * row, fw, tr(MSG_MODE), TAGS({GTTX_Border, TRUE}));
    g = add(g, &ng, BUTTON_KIND, G_MODE_PICK, fx + fw + 8, top + 2 * row, bw, tr(MSG_CHOOSE), NULL);
    g = add(g, &ng, CYCLE_KIND, G_SIZE, fx, top + 3 * row, fw, tr(MSG_SIZE), TAGS({GTCY_Labels, (ULONG)size_labels}, {GTCY_Active, size}));
    g = add(g, &ng, CYCLE_KIND, G_AUDIO, fx, top + 4 * row, fw, tr(MSG_AUDIO), TAGS({GTCY_Labels, (ULONG)audio_labels}, {GTCY_Active, audio}));
    g = add(g, &ng, CYCLE_KIND, G_MUSIC, fx, top + 5 * row, fw, tr(MSG_MUSIC), TAGS({GTCY_Labels, (ULONG)music_labels}, {GTCY_Active, music}));
    g = add(g, &ng, STRING_KIND, G_MODS, fx, top + 6 * row, fw, tr(MSG_MODS), TAGS({GTST_String, (ULONG)mods}, {GTST_MaxChars, 298}));
    g = add(g, &ng, BUTTON_KIND, G_MODS_PICK, fx + fw + 8, top + 6 * row, bw, tr(MSG_CHOOSE), NULL);
    g = add(g, &ng, CYCLE_KIND, G_FIELD, fx, top + 7 * row, fw, tr(MSG_FIELD), TAGS({GTCY_Labels, (ULONG)field_labels}, {GTCY_Active, field}));
    g = add(g, &ng, CYCLE_KIND, G_FONTS, fx, top + 8 * row, fw, tr(MSG_FONTS), TAGS({GTCY_Labels, (ULONG)fonts_labels}, {GTCY_Active, fonts}));
    g = add(g, &ng, CYCLE_KIND, G_WINDOWS, fx, top + 9 * row, fw, tr(MSG_WINDOWS), TAGS({GTCY_Labels, (ULONG)windows_labels}, {GTCY_Active, windows}));
    g = add(g, &ng, STRING_KIND, G_BACKDROP, fx, top + 10 * row, fw, tr(MSG_BACKDROP), TAGS({GTST_String, (ULONG)backdrop}, {GTST_MaxChars, 298}));
    g = add(g, &ng, BUTTON_KIND, G_BACKDROP_PICK, fx + fw + 8, top + 10 * row, bw, tr(MSG_CHOOSE), NULL);
    g = add(g, &ng, BUTTON_KIND, G_PLAY, lx, top + 11 * row + 4, text_width(scr, tr(MSG_PLAY)) + 16, tr(MSG_PLAY), NULL);
    g = add(g, &ng, BUTTON_KIND, G_SAVE, (width - bw) / 2, top + 11 * row + 4, bw, tr(MSG_SAVE), NULL);
    g = add(g, &ng, BUTTON_KIND, G_QUIT, width - 8 - bw - scr->WBorRight, top + 11 * row + 4, bw, tr(MSG_CANCEL), NULL);
    if (!g) goto out;

    win = OpenWindowTags(NULL,
        WA_Title, (ULONG)tr(MSG_TITLE), WA_PubScreen, (ULONG)scr,
        WA_Left, (scr->Width - width) / 2, WA_Top, (scr->Height - height) / 2,
        WA_Width, width, WA_Height, height,
        WA_Gadgets, (ULONG)glist, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | BUTTONIDCMP | CYCLEIDCMP | STRINGIDCMP,
        TAG_DONE);
    if (!win) goto out;
    GT_RefreshWindow(win, NULL);
    show_mode();
#ifdef __MORPHOS__
    grey_out();
#endif
    rc = 0;

    while (!done) {
        struct IntuiMessage *m;
        WaitPort(win->UserPort);
        while (!done && (m = GT_GetIMsg(win->UserPort))) {
            ULONG class = m->Class;
            UWORD code = m->Code;
            int id = (class == IDCMP_GADGETUP) ? ((struct Gadget *)m->IAddress)->GadgetID : 0;
            GT_ReplyIMsg(m);
            if (class == IDCMP_CLOSEWINDOW) done = 1;
            else if (class == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(win); GT_EndRefresh(win, TRUE); }
            else switch (id) {
            case G_ASSETS_PICK: read_strings(); pick_drawer(G_ASSETS, assets); break;
            case G_MODS_PICK: read_strings(); pick_drawer(G_MODS, mods); break;
            case G_BACKDROP_PICK: read_strings(); pick_drawer(G_BACKDROP, backdrop); break;
            case G_WINDOWS: windows = code; break;
            case G_MODE_PICK: pick_mode(); break;
            case G_SCREEN: own_screen = code; if (own_screen && !modeid) pick_mode(); break;
            case G_SIZE: size = code; break;
            case G_FIELD: field = code; break;
            case G_FONTS: fonts = code; break;
            case G_AUDIO: audio = code; break;
            case G_MUSIC: music = code; break;
            case G_SAVE: if (save()) done = 1; break;
            case G_PLAY: if (save()) done = play = 1; break;
            case G_QUIT: done = 1; break;
            }
        }
    }

out:
    if (win) CloseWindow(win);
    if (glist) FreeGadgets(glist);
    if (vi) FreeVisualInfo(vi);
    if (scr) UnlockPubScreen(NULL, scr);
    if (LocaleBase) {
        CloseCatalog(catalog);
        CloseLibrary((struct Library *)LocaleBase);
    }
    if (AslBase) CloseLibrary(AslBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (play) {
        /* PROGDIR: is not valid inside the new shell: pass the full path */
        char path[400];
        if (NameFromLock(GetProgramDir(), (STRPTR)(path + 1), sizeof(path) - 2)) {
            path[0] = '"';
            AddPart((STRPTR)(path + 1), (CONST_STRPTR)"viceroy", sizeof(path) - 2);
            strcat(path, "\"");
            SystemTags((CONST_STRPTR)path, NP_StackSize, 1000000, TAG_DONE);
        }
    }
    return rc;
}
