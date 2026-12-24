/* The mouse and the Apple TV's remote in the menus. The mouse: what it is on is chosen, and a click takes it. The menus have no such thing. Each line only knows which
   line is above, below and beside it, so those steps are followed from the chosen line to find all that can be chosen, and the
   one the mouse is on is entered by the last step alone: one press, with its sound and whatever else the menu does on the way.
   Clicks are buttons on the person's controller. Nothing here changes what a controller or a keyboard does. */
#include "mwScreenEngine/GameVariables.h"
#include "mwScreenEngine/Screen.h"
#include "mwScreenEngine/ScreenAction.h"
#include "mwScreenEngine/ScreenActionStack.h"
#include "mwScreenEngine/ScreenEvent.h"
#include "mwScreenEngine/ScreenMgr.h"
#include "mwScreenEngine/ScreenObject.h"
#include "mwScreenEngine/ScreenParams.h"
#include "mwScreenEngine/ScreenPoly.h"
#include "mwScreenEngine/ScreenSCtl.h"
#include "mwScreenEngine/ScreenText.h"
extern "C" {
#include "game/game_info.h"
#include "scene.h"
#include "online.h"
#include "outfits.h"
extern int screen_width, screen_height;
int native_cell_open(int slot);
void native_poly_corner(ScreenPoly* p, ScreenMatrixStack* of, int i, float* x, float* y);
ScreenMgr* native_screens(void);
int native_text_button(const char* text, float down);
int native_first_profile(const char* text);
extern int profile_code_state[2];       /* 0: no profile is chosen, 7: there is one; else its list or a message is open */
}
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

enum { FOCUS = 0x3E8, SOUND = 0x138A, REFRESH = 0x7DB, REFRESH_ALL = 0x7E3, CELL = 0x1F40, ELSE_ = 0x429, SHEET_UP = 0x53500060, SHEET_DOWN, SHEET_LEFT, SHEET_RIGHT,
       TEXT_SHEET = 0x53505348, PICTURE_SHEET = 0x53505349, ARROW_LIGHTS = 0x927CF, TELL = 0x3EC, CHANGE = 0x2B03, FIRST_VOLUME = 0x2B5C, LAST_VOLUME = 0x2B60, MOST = 64, DEPTH = 16 };

Pointer mouse;
float mouse_x, mouse_y;         /* on the menus' 640 by 480 */
bool moved, pressed;            /* not dealt with yet */
int settle;                     /* ticks left for the menu to follow the mouse before a click counts */
bool asked;                     /* the menu took buttons in the last step */
unsigned int hold;              /* what the click presses, for as long as it is held */
bool fresh;                     /* not pressed yet */
int now = 1;                    /* the picture last gathered */
const void* refused;            /* a line that could not be entered; not again until the mouse has been elsewhere */

struct Box { float l, t, r, b; bool has(float x, float y, float more = 0) const { return x >= l - more && x <= r + more && y >= t - more && y <= b + more; } };

bool holds(const SEObject_t* o) { return o && (o->typeTag == kScreenTagOBJ || o->typeTag == kScreenTagGROP); }
bool on(const ScreenObject* o, unsigned int flag) { return (o->m_ext->flags & flag) != 0; }
bool is_cell(const ScreenObject* o) {      /* a fighter's place on a select screen */
    const ScreenEventList* all = o->m_ext->events;
    for (int i = 0; all && i < all->count; i++) if (all->events[i] && all->events[i]->m_id == SE_EVT_DPAD_UP) return all->events[i]->m_actionCount && all->events[i]->m_actions[0].actionType == CELL;
    return false;
}
bool in_sight(const ScreenObject* o) { for (; o; o = o->m_parent) if (!on(o, kObjectFlagVisible)) return false; return true; }
const ScreenEvent* event(ScreenObject* o, int id, int from = 0) { for (int i = from; i < o->GetNumEvents(); i++) { ScreenEvent* e = o->GetEvent(i); if (e && e->m_id == id) return e; } return 0; }

void hidden_box(const SEObject_t* o, ScreenMatrixStack* stack, Box* box, int depth = 0) {
    ScreenObject* live = (ScreenObject*)o->liveObject;
    if (live == 0 || depth > DEPTH) return;
    if (o->transform) stack = live->m_matrixStack;
    for (int i = 0; stack && o->children && i < o->children->count; i++) {
        const SEBaseElement_t* e = o->children->entries[i];
        if (holds((const SEObject_t*)e)) hidden_box((const SEObject_t*)e, stack, box, depth + 1);
        else if (e->typeTag == kScreenTagPOLY && e->liveObject) for (int k = 0; k < 4; k++) {
            float x, y;
            native_poly_corner((ScreenPoly*)e->liveObject, stack, k, &x, &y);
            box->l = fminf(box->l, x); box->r = fmaxf(box->r, x); box->t = fminf(box->t, y); box->b = fmaxf(box->b, y);
        }
    }
}
bool drawn(const ScreenNode* n, Box* box) {
    if (n == 0 || n->m_drawn == 0 || now - n->m_drawn > 1) return false;
    memcpy(box, n->m_box, sizeof *box);
    return true;
}
/* Where it is drawn; or, for a fighter's place on the select screens, where its frame would be if it were chosen. */
bool place(const ScreenObject* o, Box* box) {
    static const Box none = {1e6f, 1e6f, -1e6f, -1e6f};
    if (!in_sight(o)) return false;
    bool cell = is_cell(o);
    if (!cell && drawn(o, box)) return true;
    ScreenMatrixStack* stack = 0;
    for (const ScreenObject* p = o; p && stack == 0; p = p->m_parent) if (p->m_ext->transform) stack = p->m_matrixStack;
    *box = none;
    hidden_box(o->m_ext, stack, box);
    if (cell) { float w = (box->r - box->l) * 0.2f, h = (box->b - box->t) * 0.2f; box->l += w; box->r -= w; box->t += h; box->b -= h; }     /* the frame's glow */
    return box->l < box->r;
}

int focus_index(ScreenObject* o, int user) { return user > 0 && o->GetFocus(user) == 0 ? 0 : user; }

/* The list a part stands in; groups on the way to it are not parts of their own. */
SEElements_t* list_with(const SEObject_t* in, const SEObject_t* o, int depth = 0) {
    for (int i = 0; in->children && depth < DEPTH && i < in->children->count; i++) {
        const SEObject_t* e = (const SEObject_t*)in->children->entries[i];
        if (e == o) return in->children;
        if (e->typeTag == kScreenTagGROP) if (SEElements_t* found = list_with(e, o, depth + 1)) return found;
    }
    return 0;
}

/* Where a step leads from a line that is chosen; 0 if the step does something else. */
ScreenObject* step(ScreenObject* from, int id, int user) {
    ScreenObject* o = from;
    for (int tries = 0; o && tries < MOST; tries++) {
        ScreenObject* to = 0;
        for (int i = 0; to == 0 && i < o->GetNumEvents(); i++) {
            ScreenEvent* e = o->GetEvent(i);
            if (e == 0 || e->m_id != id) continue;
            for (int k = 0; to == 0 && k < e->m_actionCount; k++) {
                ScreenParams* p = e->GetParams(k);
                int does = e->GetAction(k);
                if (does == FOCUS) to = p->GetScreenObject(0);
                if (does == kArgSetFocus && p->GetInt(0) == user) to = p->GetScreenObject(1);
                if (does == CELL && o->m_parent) {
                    int cell = p->GetInt(1);
                    SEElements_t* all = list_with(o->m_parent->m_ext, o->m_ext);
                    if (all && cell >= 0 && cell < all->count && holds((SEObject_t*)all->entries[cell]) && native_cell_open(cell)) return (ScreenObject*)all->entries[cell]->liveObject;
                    return 0;
                }
            }
        }
        if (to == 0 || to == from || to->m_parent != from->m_parent) return 0;
        if (on(to, kObjectFlagEnabled)) return to;
        o = to;         /* the menu itself goes on past a line that is switched off */
    }
    return 0;
}

struct Sheet {          /* a table that is one part: its rows and columns are chosen by number */
    SpreadSheet* all;
    bool rows, columns;
    ScreenNode* cell(int x, int y) const {
        int i = x + y * all->visibleColumns;
        return all->m_ext->classInfo->typeId == TEXT_SHEET ? (ScreenNode*)((SpreadSheet_text*)all)->cells[i] : (ScreenNode*)((SpreadSheet_image*)all)->cells[i];
    }
    bool under(float x, float y, int* column, int* row) const {
        Box whole = {1e6f, 1e6f, -1e6f, -1e6f}, b;
        float best = 1e12f;
        for (int r = 0; r < all->visibleRows && r + all->firstRow < all->rowCount; r++) for (int c = 0; c < all->visibleColumns && c + all->firstColumn < all->columnCount; c++) {
            if (!drawn(cell(c, r), &b)) continue;
            whole.l = fminf(whole.l, b.l); whole.r = fmaxf(whole.r, b.r); whole.t = fminf(whole.t, b.t); whole.b = fmaxf(whole.b, b.b);
            float dx = columns ? x - (b.l + b.r) / 2 : 0, dy = y - (b.t + b.b) / 2, far = dx * dx + dy * dy;
            if (far < best) { best = far; *column = columns ? c + all->firstColumn : all->currentColumn; *row = r + all->firstRow; }
        }
        return best < 1e12f && whole.has(x, y, 6);
    }
};
bool sheet_of(ScreenObject* o, Sheet* s) {
    SEObjectClassInfo* c = o->m_ext->classInfo;
    s->rows = s->columns = false;
    if (c == 0 || (c->typeId != TEXT_SHEET && c->typeId != PICTURE_SHEET)) return false;
    for (int i = 0; i < o->GetNumEvents(); i++) if (ScreenEvent* e = o->GetEvent(i)) if (e->m_id >= SE_EVT_DPAD_UP && e->m_id <= SE_EVT_DPAD_RIGHT)
        for (int k = 0; k < e->m_actionCount; k++) {
            int does = e->GetAction(k);
            if (does == SHEET_UP || does == SHEET_DOWN) s->rows = true;
            if (does == SHEET_LEFT || does == SHEET_RIGHT) s->columns = true;
        }
    s->all = (SpreadSheet*)o;
    return (s->rows || s->columns) && s->all->hasGameVariables && s->all->rowCount > 0 && s->all->columnCount > 0;
}

/* Whether a button does more here than make a sound, or lead back to the same line. */
bool does_something(ScreenObject* o, int id) {
    for (int i = 0; i < o->GetNumEvents(); i++) if (ScreenEvent* e = o->GetEvent(i)) if (e->m_id == id) for (int k = 0; k < e->m_actionCount; k++) {
        int does = e->GetAction(k);
        if (does == SOUND || does == REFRESH || does == REFRESH_ALL || does == ELSE_) continue;
        if (does == FOCUS && e->GetParams(k)->GetScreenObject(0) == o) continue;
        return true;
    }
    return false;
}

/* The number an option's line changes; 0 if it does not. */
int option_of(ScreenObject* line) {
    for (int i = 0; i < line->GetNumEvents(); i++) if (ScreenEvent* e = line->GetEvent(i)) if (e->m_id == SE_EVT_DPAD_RIGHT) for (int k = 0; k < e->m_actionCount; k++)
        if (e->GetAction(k) == CHANGE) return e->GetParams(k)->GetResourceID(0);
    return 0;
}
int turned, turned_from, turned_ticks;      /* an option a click has just moved on. At its last value it goes back instead, so that ON and OFF take turns */

/* The arrow beside an option's value: pressing left or right makes it light up. */
bool arrow(ScreenObject* line, int id, Box* box) {
    for (int i = 0; i < line->GetNumEvents(); i++) if (ScreenEvent* e = line->GetEvent(i)) if (e->m_id == id) for (int k = 0; k < e->m_actionCount; k++)
        if (e->GetAction(k) == TELL && e->GetParams(k)->GetCount() > 1 && e->GetParams(k)->GetInt(1) == ARROW_LIGHTS) return place(e->GetParams(k)->GetScreenObject(0), box);
    return false;
}

struct Chain { ScreenObject* part[DEPTH]; int count; };        /* what is chosen, from the whole screen to the smallest part */
void chain_of(ScreenObject* root, int user, Chain* c) {
    c->count = 0;
    for (ScreenObject* o = root; o && c->count < DEPTH; o = o->GetFocus(focus_index(o, user))) c->part[c->count++] = o;
}

struct List { ScreenObject* line[MOST]; int count; };
void list_of(ScreenObject* chosen, int user, List* l) {
    l->count = 0;
    l->line[l->count++] = chosen;
    for (int i = 0; i < l->count; i++) for (int id = SE_EVT_DPAD_UP; id <= SE_EVT_DPAD_RIGHT; id++) {
        ScreenObject* to = step(l->line[i], id, user);
        int k = 0;
        while (k < l->count && l->line[k] != to) k++;
        if (to && k == l->count && k < MOST) l->line[l->count++] = to;
    }
}

bool enter(ScreenMgr* mgr, ScreenObject* chosen, ScreenObject* to, const List* l, int user) {
    for (int i = -1; i < l->count; i++) for (int id = SE_EVT_DPAD_UP; id <= SE_EVT_DPAD_RIGHT; id++) {
        ScreenObject* beside = i < 0 ? chosen : l->line[i];
        if (step(beside, id, user) != to || beside == to) continue;
        ScreenObject* parent = chosen->m_parent;
        int index = focus_index(parent, user);
        if (beside != chosen) { chosen->FireEvent(mgr, SE_EVT_FOCUS_LOSE, index, 0); parent->m_focus[index] = beside; }
        mgr->FireEvent(id, user, 0);
        return true;
    }
    return false;
}

/* The mouse moved: choose what it is on now. */
bool follow(ScreenMgr* mgr, const Chain* c, int user) {
    static List l;
    for (int i = c->count - 1; i >= 0; i--) {
        ScreenObject* o = c->part[i];
        Sheet s;
        int column, row;
        if (sheet_of(o, &s) && in_sight(o) && s.under(mouse_x, mouse_y, &column, &row)) {
            SpreadSheet* t = s.all;
            if (row == t->currentRow && column == t->currentColumn) return false;
            if (row != t->currentRow && !s.rows) return false;
            int id;
            if (row != t->currentRow) { id = row > 0 ? SE_EVT_DPAD_DOWN : SE_EVT_DPAD_UP; t->currentColumn = column; t->currentRow = row > 0 ? row - 1 : row + 1; }
            else { id = column > 0 ? SE_EVT_DPAD_RIGHT : SE_EVT_DPAD_LEFT; t->currentColumn = column > 0 ? column - 1 : column + 1; }
            t->SubmitOption();
            mgr->FireEvent(id, user, 0);
            return true;
        }
        if (i == 0) break;
        list_of(o, user, &l);
        if (l.count < 2) continue;
        ScreenObject* best = 0;
        float nearest = 1e12f;
        for (int k = 0; k < l.count; k++) {
            Box b;
            if (!on(l.line[k], kObjectFlagEnabled) || !place(l.line[k], &b)) continue;
            if (getenv("MKD_POINTER")) printf("%s %d of %d: %.0f %.0f %.0f %.0f%s\n", mgr->m_stack[mgr->m_activeCount]->GetName(), k, l.count, b.l, b.t, b.r, b.b, l.line[k] == o ? " chosen" : "");
            if (!b.has(mouse_x, mouse_y, 4)) continue;
            float x = (mouse_x - (b.l + b.r) / 2) / (b.r - b.l + 1), y = (mouse_y - (b.t + b.b) / 2) / (b.b - b.t + 1), far = x * x + y * y;
            if (far < nearest) { nearest = far; best = l.line[k]; }
        }
        if (getenv("MKD_POINTER")) printf("mouse %.0f %.0f: %s\n", mouse_x, mouse_y, best == 0 ? "beside" : best == o ? "chosen" : best == refused ? "refused" : "to choose");
        if (best == 0) continue;
        if (best == o) { refused = 0; return false; }
        if (best == refused) return false;
        refused = best;
        return enter(mgr, o, best, &l, user);
    }
    return false;
}

unsigned int bit_of(int id) {
    switch (id) {
    case SE_EVT_DPAD_UP: return PAD_UP; case SE_EVT_DPAD_DOWN: return PAD_DOWN; case SE_EVT_DPAD_LEFT: return PAD_LEFT; case SE_EVT_DPAD_RIGHT: return PAD_RIGHT;
    case SE_EVT_L2: return PAD_ITEM; case SE_EVT_FACE_Y: return PAD_2; case SE_EVT_BACK: return PAD_1; case SE_EVT_START: return PAD_START;
    }
    return PAD_3;
}

/* The signs that say what a button does, such as DONE with a cross beside it: a click on one presses that button. */
#ifdef MKD_PS2
enum { GC_B = PAD_2 };          /* the PS2's select screen has the GameCube's button beside CANCEL */
#else
enum { GC_B = PAD_1 };
#endif
unsigned int button_of(const char* picture) {
    static const struct { const char* name; unsigned int bit; } all[] = {
        {"Ps2_x_btn", PAD_3}, {"Ps2_triangle_btn", PAD_2}, {"Ps2_circle_btn", PAD_4}, {"Ps2_square_btn", PAD_1}, {"Ps2_L1_btn", PAD_STYLE}, {"Ps2_R1_btn", PAD_THROW},
        {"GC_A_btn", PAD_3}, {"GC_B_btn", GC_B}, {"GC_X_btn", PAD_4}, {"GC_Y_btn", PAD_2}, {"GC_L_btn", PAD_STYLE}, {"GC_R_btn", PAD_THROW}};
    const char* file = picture ? strrchr(picture, '\\') : 0;
    if (file) picture = file + 1;
    for (size_t i = 0; picture && i < sizeof all / sizeof *all; i++) if (!strcasecmp(picture, all[i].name)) return all[i].bit;
    return 0;
}
void sign(const SEObject_t* o, unsigned int* bit, float* nearest, int depth = 0) {
    unsigned int button = 0;
    int buttons = 0, texts = 0;
    if (depth > DEPTH || !(o->flags & kObjectFlagVisible) || !o->children) return;
    for (int i = 0; i < o->children->count; i++) {
        const SEBaseElement_t* e = o->children->entries[i];
        if (holds((const SEObject_t*)e)) sign((const SEObject_t*)e, bit, nearest, depth + 1);
        else if (e->typeTag == kScreenTagTEXT) {
            texts++;
            Box d;          /* a text with a button in some of its lines */
            if (drawn((const ScreenNode*)e->liveObject, &d) && d.has(mouse_x, mouse_y)) if (int which = native_text_button(((const SEText_t*)e)->string0, (mouse_y - d.t) / (d.b - d.t + 0.01f))) { *nearest = 0; *bit = which > 0 ? PAD_3 : PAD_2; }
        }
        else if (e->typeTag == kScreenTagPOLY) if (unsigned int b = button_of(((const SEPoly_t*)e)->textureString)) { button = b; buttons++; }
    }
    Box b;
    if (buttons && getenv("MKD_POINTER")) { Box d = {0, 0, 0, 0}; bool seen = drawn((const ScreenObject*)o->liveObject, &d); printf("sign %x, %d buttons, %d texts, %s %.0f %.0f %.0f %.0f\n", button, buttons, texts, seen ? "at" : "hidden", d.l, d.t, d.r, d.b); }
    if (buttons != 1 || texts != 1 || !drawn((const ScreenObject*)o->liveObject, &b) || o->liveObject->m_alpha < 16 || !b.has(mouse_x, mouse_y) || b.r - b.l > 240 || b.b - b.t > 70) return;
    float far = fabsf(mouse_x - (b.l + b.r) / 2);
    if (far < *nearest) { *nearest = far; *bit = button; }
}

/* A volume's bar: a press of an arrow is one step of a hundred. So first it is set beside where it is wanted, and the press does the rest. */
bool dragging;
unsigned int set_volume_to(int option, int wanted) {
    int now_at = ScreenControl::m_pGameVariables->GetInt(option);
    wanted = wanted < 0 ? 0 : wanted > 100 ? 100 : wanted;
    if (wanted == now_at) return 0;
    ScreenControl::m_pGameVariables->SetInt(0, option, wanted > now_at ? wanted - 1 : wanted + 1);
    return wanted > now_at ? PAD_RIGHT : PAD_LEFT;
}
bool volume_line(const Chain* c, int* option, Box* left, Box* right) {
    for (int i = c->count - 1; i >= 0; i--) {
        *option = option_of(c->part[i]);
        if (*option >= FIRST_VOLUME && *option <= LAST_VOLUME) return arrow(c->part[i], SE_EVT_DPAD_LEFT, left) && arrow(c->part[i], SE_EVT_DPAD_RIGHT, right);
    }
    return false;
}
unsigned int volume_here(int option, const Box* left, const Box* right) { return set_volume_to(option, (int)lroundf((mouse_x - left->r) / (right->l - left->r) * 100)); }

/* The main menu's line at the bottom, where the profile's name and "CHANGE PROFILE" take turns: L1 opens the list. */
bool profile_line() {
    static const Box line = {270, 402, 480, 448};
    ScreenMgr* m = native_screens();
    return !strcmp(m->m_stack[m->m_activeCount]->GetName(), "m_mode_select") && (profile_code_state[0] == 0 || profile_code_state[0] == 7) && line.has(mouse_x, mouse_y);
}

/* What a click means here. */
unsigned int click(const Chain* c, int user) {
    static List l;
    unsigned int said = 0;
    float nearest = 1e12f;
    sign(c->part[0]->m_ext, &said, &nearest);
    if (said) return said;
    if (pointer_on_fighters(user) && outfits_under(mouse_x, mouse_y)) return pointer_outfit_button();
    if (profile_line()) return PAD_STYLE;
    bool choice = false, on_it = false, takes = false, starts = false, sideways = false;
    for (int i = c->count - 1; i >= 0; i--) {
        ScreenObject* o = c->part[i];
        Sheet s;
        Box b, left, right;
        int column, row;
        if (does_something(o, SE_EVT_CONFIRM)) takes = true;
        if (does_something(o, SE_EVT_START)) starts = true;
        bool turns = !step(o, SE_EVT_DPAD_LEFT, user) && !step(o, SE_EVT_DPAD_RIGHT, user) && (does_something(o, SE_EVT_DPAD_LEFT) || does_something(o, SE_EVT_DPAD_RIGHT));
        if (sheet_of(o, &s)) {
            choice = true;
            if (s.under(mouse_x, mouse_y, &column, &row) && row == s.all->currentRow && column == s.all->currentColumn) on_it = true;
            if (!s.columns && turns) sideways = true;
            continue;
        }
        if (turns && arrow(o, SE_EVT_DPAD_LEFT, &left) && arrow(o, SE_EVT_DPAD_RIGHT, &right)) {      /* an option's value: the nearer arrow */
            if (!place(o, &b) || !b.has(mouse_x, mouse_y, 4)) return 0;
            int option = option_of(o);
            bool volume = option >= FIRST_VOLUME && option <= LAST_VOLUME;
            if (volume && !online_on() && mouse_x > left.r && mouse_x < right.l) { dragging = true; return volume_here(option, &left, &right); }
            if (mouse_x > left.l - 12 && mouse_x < left.r + 12) return PAD_LEFT;
            if (option && !volume && mouse_x < right.l - 12) { turned = option; turned_from = ScreenControl::m_pGameVariables->GetInt(option); turned_ticks = 6; }
            return PAD_RIGHT;
        }
        if (turns) sideways = true;
        if (i > 0) {
            list_of(o, user, &l);
            if (l.count > 1) { choice = true; if (place(o, &b) && b.has(mouse_x, mouse_y, 4)) on_it = true; }
        }
    }
    if (choice && on_it && takes) return PAD_3;
    if (sideways) {             /* pictures or pages to go through: the sides of the screen turn them */
        float at = mouse.x;
        if (!takes) return at < 0.5f ? PAD_LEFT : PAD_RIGHT;
        if (at < 0.35f) return PAD_LEFT;
        if (at > 0.65f) return PAD_RIGHT;
        return PAD_3;
    }
    if (choice) return 0;
    return !takes && starts ? PAD_START : PAD_3;
}

bool first_profile(const SEObject_t* o, int depth = 0) {
    for (int i = 0; depth <= DEPTH && o->children && i < o->children->count; i++) {
        const SEBaseElement_t* e = o->children->entries[i];
        if (e->typeTag == kScreenTagTEXT ? native_first_profile(((const SEText_t*)e)->string0) : holds((const SEObject_t*)e) && first_profile((const SEObject_t*)e, depth + 1)) return true;
    }
    return false;
}
unsigned int back(const Chain* c) {
    if (c->count && first_profile(c->part[0]->m_ext)) return PAD_2;       /* its other buttons are for memory cards */
#ifdef MKD_PS2
    static const int ways[] = {SE_EVT_BACK, SE_EVT_FACE_Y, SE_EVT_L2};         /* on the select screens L2 opens the handicap */
#else
    static const int ways[] = {SE_EVT_BACK, SE_EVT_L2, SE_EVT_FACE_Y};
#endif
    for (size_t w = 0; w < sizeof ways / sizeof *ways; w++) for (int i = 0; i < c->count; i++) if (does_something(c->part[i], ways[w])) return bit_of(ways[w]);
    return 0;
}

#ifdef MKD_PS2
enum { BACK_BUTTON = PAD_2 };
#else
enum { BACK_BUTTON = PAD_1 };
#endif

int wheel_left;         /* notches still to turn into presses */

}

extern "C" void native_box_keep(void* node, const float box[5]) { ScreenNode* n = (ScreenNode*)node; memcpy(n->m_box, box, sizeof n->m_box); n->m_alpha = box[4]; n->m_drawn = now; }
extern "C" void pointer_picture(void) { now++; }

int pointer_pad(void) { if (online_on()) return online_me(); return g_game_info.pads[0].player == 0 && g_game_info.pads[1].player != 0; }

static bool screen_open(void) { ScreenMgr* m = native_screens(); return m->m_activeCount >= 0 && m->m_stack[m->m_activeCount]; }

/* The parts that are not made of the menus' screens say each step what they wait for. */
static struct { int how, left, signs, board, board_left, place; struct { float l, b, r, t; unsigned int bit; } sign[24]; } part;
static bool nudged;
int pointer_no_back(void) { return part.left && part.how == 3 && !screen_open(); }
void native_asks(int how) { part.how = how; part.left = 3; part.signs = 0; }
void native_button(int x, int y, int w, int h, int id) {
    if (part.signs == 24) return;
    part.sign[part.signs].l = x; part.sign[part.signs].b = y; part.sign[part.signs].r = x + w; part.sign[part.signs].t = y + h;
    part.sign[part.signs++].bit = 1u << id;
}
void native_board_place(int place) { part.place = place; }
void native_board(int button) { part.board = button; part.board_left = 3; part.signs = 0; }
static struct { int moved, click, back; } on_page;
int pointer_page(float* x, float* y, int* click, int* back) {
    int moved = on_page.moved;
    *x = mouse_x; *y = mouse_y; *click = on_page.click; *back = on_page.back;
    on_page.moved = on_page.click = on_page.back = 0;
    return moved;
}
int pointer_at(float* x, float* y) { if (online_on()) nudged = false; *x = mouse.x; *y = mouse.y; int m = nudged; nudged = false; return m; }

static unsigned int part_click(void) {
    float x = mouse.x * screen_width, y = (1 - mouse.y) * screen_height;
    if (part.left == 0 && part.board_left == 0) return flow_place() == PLACE_TITLE ? PAD_START : PAD_3;
    for (int i = 0; i < part.signs; i++) if (x >= part.sign[i].l && x <= part.sign[i].r && y >= part.sign[i].b && y <= part.sign[i].t) return part.sign[i].bit;
    if (part.board_left) return part.board ? 1u << part.board : 0;
    if (part.how == 2) return 0;
    if (part.how == 1) {        /* the Krypt: a stone lies ahead, and others on every side */
        if (mouse.x < 0.25f && mouse.y > 0.8f) return PAD_STYLE;        /* the wallet */
        if (mouse.x < 0.36f) return PAD_LEFT;
        if (mouse.x > 0.64f) return PAD_RIGHT;
        if (mouse.y < 0.33f) return PAD_UP;
        if (mouse.y > 0.78f) return PAD_DOWN;
    }
    return PAD_3;
}

int pointer_wanted(void) {
    int where = flow_place();
    if (where == PLACE_FIGHT) return fight_paused() || screen_open() || part.left;
    if (where == PLACE_KONQUEST) return screen_open() || part.left;
    return 1;
}

int pointer_wraps(int direction) {
    ScreenMgr* m = native_screens();
    if (!screen_open() || pause_options_up() || quests_up()) return 0;
    int pad = pointer_pad(), user = g_game_info.pads[pad].player ? g_game_info.pads[pad].player->plyr_num + 1 : 0;
    int id = direction == PAD_UP ? SE_EVT_DPAD_UP : direction == PAD_DOWN ? SE_EVT_DPAD_DOWN : direction == PAD_LEFT ? SE_EVT_DPAD_LEFT : SE_EVT_DPAD_RIGHT;
    Chain c;
    chain_of(m->m_stack[m->m_activeCount]->GetRoot(), user, &c);
    for (int i = c.count - 1; i > 0; i--) if (ScreenObject* to = step(c.part[i], id, user)) {
        Box a, b;
        if (!place(c.part[i], &a) || !place(to, &b)) return 0;
        float x = b.l + b.r - a.l - a.r, y = b.t + b.b - a.t - a.b;
        return id == SE_EVT_DPAD_UP ? y > 0 : id == SE_EVT_DPAD_DOWN ? y < 0 : id == SE_EVT_DPAD_LEFT ? x > 0 : x < 0;
    }
    return 0;
}

/* From the menus' own reading of a controller, once a step and only while they listen. */
extern "C" void native_pointer(ScreenMgr* mgr, int port, int user) {
    if (online_on()) { if (port == pointer_pad()) asked = true; moved = pressed = false; settle = turned_ticks = 0; return; }       /* only buttons reach the other player's game */
    if (port != pointer_pad() || !screen_open()) return;
    asked = true;
    if (!moved && !pressed && settle == 0 && turned_ticks == 0) return;
    if (mgr->m_eventsEnabled == 0 || mgr->GetActionStack()->IsActionBlockingEvents()) return;
    Chain c;
    chain_of(mgr->m_stack[mgr->m_activeCount]->GetRoot(), user, &c);
    if (settle && --settle == 0) for (int i = 0; i < c.count; i++) if (c.part[i] == refused) refused = 0;
    if (turned_ticks && --turned_ticks == 0 && ScreenControl::m_pGameVariables->GetInt(turned) == turned_from) { hold = PAD_LEFT; fresh = true; return; }
    if (dragging) {
        Box left, right;
        int option;
        if (!(mouse.choose & 1) || !volume_line(&c, &option, &left, &right)) dragging = false;
        else { if (moved && !hold) { hold = volume_here(option, &left, &right); fresh = true; moved = false; } return; }
    }
    if (moved && settle == 0) { if (follow(mgr, &c, user)) settle = 4; moved = false; }
    else if (pressed && settle == 0) { hold = click(&c, user); fresh = true; pressed = false; }
}

static void chosen_now(Chain* c) {
    ScreenMgr* m = native_screens();
    int pad = pointer_pad();
    chain_of(m->m_stack[m->m_activeCount]->GetRoot(), g_game_info.pads[pad].player ? g_game_info.pads[pad].player->plyr_num + 1 : 0, c);
}

/* The button that goes back from here; it is not the same one on every screen. */
unsigned int pointer_back(void) {
    if (!screen_open()) return BACK_BUTTON;
    Chain c;
    chosen_now(&c);
    unsigned int w = back(&c);
    return w ? w : BACK_BUTTON;
}

unsigned int pointer_usual_back(void) { return BACK_BUTTON; }

/* ---- the outfits on the character select: src/outfits.c ---- */

unsigned int pointer_outfit_button(void) { return BACK_BUTTON == PAD_1 ? PAD_4 : PAD_1; }      /* the one beside the button that goes back; X on an Xbox gamepad either way */
int pointer_on_fighters(int user) {
    ScreenMgr* m = native_screens();
    if (!screen_open() || m->m_eventsEnabled == 0) return 0;
    const char* name = m->m_stack[m->m_activeCount]->GetName();
    if (strcmp(name, "p_select") && strcmp(name, "p_practice")) return 0;
    Chain c;
    chain_of(m->m_stack[m->m_activeCount]->GetRoot(), user, &c);
    return c.count && is_cell(c.part[c.count - 1]);
}

unsigned int pointer_main(void) {
    if (flow_place() == PLACE_TITLE) return PAD_START;
    if (!screen_open()) return PAD_3;
    Chain c;
    bool takes = false, starts = false;
    chosen_now(&c);
    for (int i = 0; i < c.count; i++) { takes |= does_something(c.part[i], SE_EVT_CONFIRM); starts |= does_something(c.part[i], SE_EVT_START); }
    return !takes && starts ? PAD_START : PAD_3;
}

/* The Apple TV's remote in the menus, as in Apple's own: a finger that moves on its touch surface takes the choice along, line by
   line, and stops at the ends of a list. The surface tells how far the finger is from where it came down, and 0 when it is up. */
unsigned int remote_step(const Remote* r) {
    static const float STEP = 0.4f;         /* of the way from the middle of the surface to its edge, for each line */
    enum { STILL = 8 };                     /* steps after a click in which the finger does not count: pressing makes it slip */
    static float last[2], way[2];
    static int still;
    static bool pressed_last;
    unsigned int b = r->ring;
    float to[2] = {r->x, r->y}, by[2] = {to[0] - last[0], to[1] - last[1]};
    bool up = to[0] == 0 && to[1] == 0, down_now = last[0] == 0 && last[1] == 0;
    memcpy(last, to, sizeof last);
    if (!pointer_wanted()) { way[0] = way[1] = 0; pressed_last = false; still = 0; return 0; }      /* only where the finger is, so that a menu does not start with a jump */
    if (r->click) { b |= flow_place() == PLACE_TITLE ? PAD_START : PAD_3; still = STILL; }
    if (r->back) b |= pointer_back();
    if (r->start) b |= pointer_on_fighters(pointer_pad() + 1) ? pointer_outfit_button() : PAD_START;
    if (up || (down_now && fabsf(by[0]) + fabsf(by[1]) > 0.5f)) by[0] = by[1] = 0;
    if (still) { still--; way[0] = way[1] = 0; pressed_last = false; return b; }
    if (up && fabsf(way[0]) < STEP && fabsf(way[1]) < STEP) way[0] = way[1] = 0;
    for (int i = 0; i < 2; i++) {
        if (by[i] * way[i] < 0) way[i] = 0;         /* turning round counts at once */
        way[i] += by[i];
        if (fabsf(way[i]) > 4 * STEP) way[i] = way[i] > 0 ? 4 * STEP : -4 * STEP;
    }
    if (pressed_last) { pressed_last = false; return b; }       /* a button must be up before it can be pressed again */
    int i = fabsf(way[1]) >= fabsf(way[0]);
    if (fabsf(way[i]) < STEP) return b;
    int direction = i ? (way[1] > 0 ? PAD_DOWN : PAD_UP) : way[0] > 0 ? PAD_RIGHT : PAD_LEFT;
    way[!i] = 0;
    if (pointer_wraps(direction)) { way[i] = 0; return b; }
    way[i] -= way[i] > 0 ? STEP : -STEP;
    pressed_last = true;
    if (i == 0 && screen_open()) {          /* a volume moves by a tenth */
        Chain c;
        Box left, right;
        int option;
        chosen_now(&c);
        if (volume_line(&c, &option, &left, &right)) return b | set_volume_to(option, ScreenControl::m_pGameVariables->GetInt(option) + (direction == PAD_RIGHT ? 10 : -10));
    }
    return b | direction;
}

/* In an online match a click cannot choose by itself what it is on: that would happen on one of the two computers. Instead it presses the
   buttons that lead there, one after the other, and then the one that takes it. The other player's game sees nothing but those. */
static unsigned int way_to(const Chain* c, int user) {      /* the next step to what is under the mouse; 0 if it is chosen, or nothing is there */
    static List l;
    static int from[MOST], by[MOST];
    for (int i = c->count - 1; i >= 0; i--) {
        ScreenObject* o = c->part[i];
        Sheet s;
        int column, row;
        if (sheet_of(o, &s) && in_sight(o) && s.under(mouse_x, mouse_y, &column, &row)) {
            if (row != s.all->currentRow && s.rows) return row > s.all->currentRow ? PAD_DOWN : PAD_UP;
            if (column != s.all->currentColumn && s.columns) return column > s.all->currentColumn ? PAD_RIGHT : PAD_LEFT;
            return 0;
        }
        if (i == 0) break;
        l.count = 1; l.line[0] = o;
        for (int k = 0; k < l.count; k++) for (int id = SE_EVT_DPAD_UP; id <= SE_EVT_DPAD_RIGHT; id++) {
            ScreenObject* to = step(l.line[k], id, user);
            int m = 0;
            while (m < l.count && l.line[m] != to) m++;
            if (to && m == l.count && m < MOST) { from[m] = k; by[m] = id; l.line[l.count++] = to; }
        }
        int best = -1;
        float nearest = 1e12f;
        for (int k = 0; l.count > 1 && k < l.count; k++) {
            Box b;
            if (!on(l.line[k], kObjectFlagEnabled) || !place(l.line[k], &b) || !b.has(mouse_x, mouse_y, 4)) continue;
            float x = (mouse_x - (b.l + b.r) / 2) / (b.r - b.l + 1), y = (mouse_y - (b.t + b.b) / 2) / (b.b - b.t + 1), far = x * x + y * y;
            if (far < nearest) { nearest = far; best = k; }
        }
        if (best < 0) continue;
        if (best == 0) return 0;
        while (from[best]) best = from[best];
        return bit_of(by[best]);
    }
    return 0;
}
static int ticks_since;         /* the click: only then did the board look at where the mouse is now */
static unsigned int online_click(const Pointer* p) {
    static int life, wait, rest, sent;      /* how long to go on trying; until the last press shows; after it did */
    static const void* was; static int was_at[2];
    static bool still_up;
    unsigned int b = 0;
    bool menu = asked;
    asked = false;
    if (!pointer_wanted()) { life = 0; wheel_left = 0; return 0; }
    if (p->back & 2) { life = 0; return pointer_back(); }
    wheel_left += p->wheel;
    wheel_left = wheel_left > 6 ? 6 : wheel_left < -6 ? -6 : wheel_left;
    if (wheel_left && !still_up) { b = wheel_left > 0 ? PAD_UP : PAD_DOWN; wheel_left -= wheel_left > 0 ? 1 : -1; still_up = true; return b; }
    still_up = false;
    if (p->choose & 2) { life = 300; wait = rest = sent = ticks_since = 0; }
    if (life == 0) return 0;
    life--;
    if (ticks_since == 0) return 0;
    if (pause_options_up() || controls_shown() || quests_up()) { life = 0; return PAD_3; }
    if (part.board_left) {
        unsigned int sign = 0;
        for (int i = 0; i < part.signs; i++) { float x = mouse.x * screen_width, y = (1 - mouse.y) * screen_height; if (x >= part.sign[i].l && x <= part.sign[i].r && y >= part.sign[i].b && y <= part.sign[i].t) sign = part.sign[i].bit; }
        if (sign || part.board) { life = 0; return sign ? sign : 1u << part.board; }
        if (part.place < 0 || sent) { if (!sent || wait-- <= 0) life = 0; return 0; }
        online_point(part.place); sent = 1; wait = 40;
        return 0;
    }
    if (part.left || !screen_open()) { life = 0; return flow_place() == PLACE_CHESS && !part.left ? 0 : part_click(); }
    if (!menu) return 0;
    ScreenMgr* m = native_screens();
    if (m->m_eventsEnabled == 0 || m->GetActionStack()->IsActionBlockingEvents()) return 0;
    Chain c;
    Sheet s;
    int at[2] = {0, 0};
    int pad = pointer_pad(), user = g_game_info.pads[pad].player ? g_game_info.pads[pad].player->plyr_num + 1 : 0;
    chain_of(m->m_stack[m->m_activeCount]->GetRoot(), user, &c);
    if (c.count == 0) return 0;
    const void* now_on = c.part[c.count - 1];
    for (int i = 0; i < c.count; i++) if (sheet_of(c.part[i], &s)) { at[0] = s.all->currentRow; at[1] = s.all->currentColumn; }
    if (wait) {
        if (now_on == was && at[0] == was_at[0] && at[1] == was_at[1]) { wait--; return 0; }
        wait = 0; rest = 3;
    }
    if (rest) { rest--; return 0; }
    if ((b = way_to(&c, user))) { was = now_on; was_at[0] = at[0]; was_at[1] = at[1]; wait = 30; return b; }
    life = 0;
    return click(&c, user);
}

void pointer_ticks_online(void) { ticks_since++; if (part.left) part.left--; if (part.board_left) part.board_left--; }
unsigned int pointer_step(const Pointer* p) {
    static bool still_up;
    unsigned int b = 0;
    bool menu = asked;
    asked = false;
    if (online_on()) {
        asked = menu; mouse = *p;
        mouse_x = p->x * screen_width - (screen_width - 640) / 2; mouse_y = p->y * 480;
        return online_click(p);
    }
    mouse = *p;
    if (controls_shown()) {
        on_page.moved |= p->moved; on_page.click |= p->choose >> 1 & 1; on_page.back |= p->back >> 1 & 1;
        moved = pressed = fresh = false; hold = 0; wheel_left = 0;
        return 0;
    }
    if (pause_options_up()) { moved = pressed = fresh = dragging = false; hold = 0; wheel_left = 0; return pause_options_point(p); }
    if (quests_up()) { moved = pressed = fresh = dragging = false; hold = 0; wheel_left = 0; return quests_point(p); }
    mouse_x = p->x * screen_width - (screen_width - 640) / 2; mouse_y = p->y * 480;
    if (part.left) part.left--;
    if (part.board_left) part.board_left--;
    if (p->moved || p->choose & 2) nudged = true;
    if (!pointer_wanted()) { moved = pressed = fresh = false; hold = 0; wheel_left = 0; return 0; }
    if (p->moved) moved = true;
    if (p->choose & 2) { pressed = true; moved = true; }
    if (fresh || (p->choose & 1 && !dragging)) b = hold; else hold = 0;
    fresh = false;
    if (menu) {
        if (p->back & 2) b |= pointer_back();
        wheel_left += p->wheel;
        if (wheel_left > 6) wheel_left = 6;
        if (wheel_left < -6) wheel_left = -6;
        if (wheel_left && !still_up) { b |= wheel_left > 0 ? PAD_UP : PAD_DOWN; wheel_left -= wheel_left > 0 ? 1 : -1; still_up = true; }
        else still_up = false;
        return b;
    }
    if (screen_open() && moved && !part.board_left && !part.left) return b;           /* the menu is busy; it hears of this when it listens again */
    /* the parts that are not made of the menus' screens */
    static int wait;
    moved = false;
    if (pressed) { pressed = false; wait = part.board_left ? 4 : 1; }      /* the board first moves its cursor to where the click was */
    if (wait && --wait == 0) { hold = part_click(); b |= hold; }
    if (part.board_left && p->wheel) b |= p->wheel > 0 ? PAD_UP : PAD_DOWN;
    if (p->back & 2) b |= pointer_back();
    return b;
}
