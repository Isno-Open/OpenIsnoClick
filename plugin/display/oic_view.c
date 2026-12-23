/* Voir oic_view.h. */
#include "oic_view.h"

#include <string.h>

#include "oic_font.h"

#define NO_VALUE     "--"
#define ELLIPSIS     ".."
#define HOLE         0xFFu   /* une colonne de courbe sans mesure : rien n'est dessiné, un trou dit la vérité */
/* Un appel en retard d'une colonne vaut aussi pour elle ; au-delà, personne n'a mesuré. */
#define LATE_COLUMNS 2u
#define ABSENT          __builtin_nanf("")

/* Un volet, tel que l'OLED le montre bien : des lames blanches, un liseré sombre, un ciel très sombre, un cadre clair. */
#define SLAT_PITCH 4
#define SLAT       0xFFFFu
#define SLAT_GAP   0x2104u
#define SKY        0x0010u
#define FRAME      0xC618u
/* Le fond d'une jauge ou d'une barre : la partie qui n'est pas remplie. */
#define TRACK      0x2104u

/* Sans la bibliothèque mathématique : elle n'a pas sa place dans un pilote. */
static bool absent(float x) { return x != x; }
static inline float higher(float a, float b) { return absent(a) || b > a ? b : a; }   /* ABSENT : l'autre */
/* sin(pi t) pour t de 0 à 1, à 0,002 près (Bhaskara) : moins d'un dixième de point sur nos cadrans. */
static float sin_pi(float t) { const float u = t * (1 - t); return 16 * u / (5 - 4 * u); }

typedef struct {
    bool shown;
    uint16_t color;
    float level;                    /* 0 à 1 ; ABSENT : pas de valeur */
    char text[OIC_VALUE_TEXT_MAX];   /* un octet par caractère de la police */
    uint8_t *columns;               /* courbe : la hauteur de chaque colonne, ou HOLE ; la plus ancienne en `head` */
    uint16_t head;
    bool begun;
    uint32_t next_ms;
    float peak;                     /* le plus fort depuis la dernière colonne */
} state_t;
struct oic_view {
    const oic_screen_t *screen;
    state_t at[];
};

oic_view_t *oic_view_new(const oic_screen_t *screen) {
    size_t fixed = sizeof(oic_view_t) + screen->count * sizeof(state_t), columns = 0;
    for (size_t i = 0; i < screen->count; i++) if (screen->widgets[i].type == OIC_WIDGET_GRAPH) columns += screen->widgets[i].w;
    oic_view_t *v = oic_alloc(fixed + columns);
    if (!v) return NULL;
    uint8_t *next = (uint8_t *)v + fixed;
    memset(next, HOLE, columns);
    v->screen = screen;
    for (size_t i = 0; i < screen->count; i++) {
        v->at[i].peak = ABSENT;
        if (screen->widgets[i].type != OIC_WIDGET_GRAPH) continue;
        v->at[i].columns = next;
        next += screen->widgets[i].w;
    }
    return v;
}

/* --- Relire ----------------------------------------------------------------------------------------------------- */

/* Le caractère suivant d'un texte UTF-8. Un octet isolé compte pour un caractère inconnu, sans lire plus loin. */
static uint32_t next_char(const unsigned char **at) {
    const unsigned char *p = *at;
    const int more = (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : 0;
    uint32_t c = more ? *p & (0x3Fu >> more) : *p < 0x80 ? *p : 0xFFFDu;
    for (int i = 1; i <= more; i++) {
        if ((p[i] & 0xC0) != 0x80) { *at = p + 1; return 0xFFFDu; }
        c = c << 6 | (p[i] & 0x3Fu);
    }
    *at = p + 1 + more;
    return c;
}
/* Ajoute un texte UTF-8, ramené à ce que la police sait écrire : une lettre accentuée perd son accent. */
static void append(char *out, const char *utf8) {
    static const char LATIN1[] = "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs" "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";   /* U+00C0 à U+00FF */
    size_t n = strlen(out);
    for (const unsigned char *p = (const unsigned char *)utf8; *p && n + 1 < OIC_VALUE_TEXT_MAX;) {
        const uint32_t c = next_char(&p);
        if (c == 0xB0) out[n++] = OIC_FONT_DEGREE;
        else if (c == 0x20AC) out[n++] = (char)OIC_FONT_EURO;
        else if (c == 0x2019) out[n++] = '\'';
        else if (c >= 0xC0 && c <= 0xFF) out[n++] = LATIN1[c - 0xC0];
        else out[n++] = c >= OIC_FONT_FIRST && c < OIC_FONT_DEGREE ? (char)c : c < OIC_FONT_FIRST || c == 0xA0 ? ' ' : '?';
    }
    out[n] = 0;
}

bool oic_read(oic_source_t source, const char *entity, oic_value_t *v) {
    *v = (oic_value_t){ 0 };
    if (!source(entity, v) || !__builtin_isfinite(v->number)) return false;
    v->text[sizeof v->text - 1] = 0;
    return true;
}
bool oic_rules_hold(const oic_rule_t *rules, uint8_t count, oic_source_t source) {
    oic_value_t v;
    for (int i = 0; i < count; i++) {
        const bool known = oic_read(source, rules[i].entity, &v);
        bool one = false;
        for (int k = 0; k < rules[i].values_count; k++) one |= rules[i].values[k] ? known && strcmp(rules[i].values[k], v.text) == 0 : !known;
        for (int k = 0; k < rules[i].ranges_count; k++) one |= known && v.number >= rules[i].ranges[k].low && v.number <= rules[i].ranges[k].high;
        if (!one) return false;
    }
    return true;
}

/* Un nombre arrondi, sans printf : la bibliothèque d'un pilote doit rester petite. */
static void write_number(float value, int precision, char *out) {
    char digits[24];
    double x = value < 0 ? -(double)value : value;
    for (int i = 0; i < precision; i++) x *= 10;
    uint64_t n = x < 1e15 ? (uint64_t)(x + 0.5) : 1000000000000000u;
    int count = 0;
    const bool minus = value < 0 && n;   /* un arrondi à zéro ne s'écrit pas « -0 » */
    do {
        if (precision && count == precision) digits[count++] = '.';
        digits[count++] = (char)('0' + n % 10);
        n /= 10;
    } while (n || count < precision + (precision ? 2 : 1));
    if (minus) *out++ = '-';
    while (count) *out++ = digits[--count];
    *out = 0;
}
/* La valeur d'un morceau, en texte. Faux : elle manque. */
static bool value_text(const oic_part_t *p, oic_source_t source, char out[OIC_VALUE_TEXT_MAX]) {
    oic_value_t v;
    if (!oic_read(source, p->entity, &v)) return false;
    if (p->kind == OIC_KIND_NUMBER) { write_number(v.number, p->precision, out); return true; }
    strcpy(out, v.text);
    for (int i = 0; i < p->words_count; i++) if (strcmp(p->words[i].word, v.text) == 0) { strncpy(out, p->words[i].shown, OIC_VALUE_TEXT_MAX - 1); out[OIC_VALUE_TEXT_MAX - 1] = 0; }
    return out[0] != 0;
}
static void write_text(const oic_widget_t *w, state_t *s, oic_source_t source) {
    char value[OIC_VALUE_TEXT_MAX];
    s->text[0] = 0;
    for (int i = 0; i < w->parts_count; i++) {
        const oic_part_t *p = &w->parts[i];
        append(s->text, p->text);
        if (!p->entity) continue;
        const bool known = value_text(p, source, value);
        if (!known && w->empty) { s->text[0] = 0; append(s->text, w->empty); return; }
        append(s->text, known ? value : NO_VALUE);
    }
}

static void push(const oic_widget_t *w, state_t *s, uint8_t height) {
    s->columns[s->head] = height;
    s->head = (uint16_t)((s->head + 1) % w->w);
}
static uint8_t height(const oic_widget_t *w, float level) { return absent(level) ? HOLE : (uint8_t)(level * (float)(w->h - 1) + 0.5f); }
static void trace(const oic_widget_t *w, state_t *s, uint32_t now) {
    if (!s->begun) { s->begun = true; s->next_ms = now; }
    const bool wait = (int32_t)(now - s->next_ms) < 0;
    const uint32_t due = wait ? 0 : (now - s->next_ms) / w->column_ms + 1;
    /* La crête d'avant va dans la colonne qui l'a vue ; la valeur d'à présent, dans la dernière. */
    if (due <= 1 || (due <= LATE_COLUMNS && absent(s->peak))) s->peak = higher(s->peak, s->level);
    if (wait) return;
    for (uint32_t i = due > w->w ? due - w->w : 0; i < due; i++) push(w, s, i == 0 ? height(w, s->peak) : i + 1 == due ? height(w, s->level) : HOLE);
    s->next_ms += due * w->column_ms;
    s->peak = ABSENT;
}

void oic_view_update(oic_view_t *view, oic_source_t source, uint32_t now_ms) {
    oic_value_t v;
    for (size_t i = 0; i < view->screen->count; i++) {
        const oic_widget_t *w = &view->screen->widgets[i];
        state_t *s = &view->at[i];
        s->shown = oic_rules_hold(w->when, w->when_count, source);
        s->color = w->color;
        for (int k = w->color_if_count; k-- > 0;) if (oic_read(source, w->color_if[k].entity, &v) && strcmp(v.text, OIC_ON) == 0) s->color = w->color_if[k].color;
        s->level = ABSENT;
        if (w->entity && oic_read(source, w->entity, &v)) {
            const float level = (v.number - w->low) / (w->high - w->low);
            s->level = level < 0 ? 0 : level > 1 ? 1 : level;
        }
        if (w->type == OIC_WIDGET_TEXT) write_text(w, s, source);
        if (w->type == OIC_WIDGET_GRAPH) trace(w, s, now_ms);
    }
}

/* --- Dessiner ---------------------------------------------------------------------------------------------------- */

typedef struct { uint8_t *px; int width, top, rows; } band_t;

/* Un rectangle, coupé à la bande. */
static void fill(const band_t *b, int x, int y, int w, int h, uint16_t color) {
    const int x1 = x + w < b->width ? x + w : b->width, y1 = y + h < b->top + b->rows ? y + h : b->top + b->rows;
    for (int j = y > b->top ? y : b->top; j < y1; j++)
        for (int i = x > 0 ? x : 0; i < x1; i++) {
            uint8_t *p = &b->px[2 * ((j - b->top) * b->width + i)];
            p[0] = (uint8_t)(color >> 8);
            p[1] = (uint8_t)color;
        }
}

static void draw_text(const band_t *b, const oic_widget_t *w, const state_t *s) {
    const int cell = OIC_CELL_W * w->scale;
    int room = w->align == OIC_ALIGN_LEFT ? b->width - w->x : w->align == OIC_ALIGN_RIGHT ? w->x : 2 * (w->x < b->width - w->x ? w->x : b->width - w->x);
    if (w->w && w->w < room) room = w->w;
    const int most = (room + w->scale) / cell, all = (int)strlen(s->text), mark = most > (int)strlen(ELLIPSIS) ? (int)strlen(ELLIPSIS) : 0;
    int kept = all <= most ? all : most - mark;   /* trop long : coupé, et ça se voit */
    while (all > most && kept > 0 && s->text[kept - 1] == ' ') kept--;
    const int count = all <= most ? all : kept + mark, wide = count * cell - w->scale;
    const int x = w->align == OIC_ALIGN_LEFT ? w->x : w->align == OIC_ALIGN_RIGHT ? w->x - wide : w->x - wide / 2;
    for (int i = 0; i < count; i++) {
        const uint8_t *glyph = OIC_FONT[(uint8_t)(i < kept ? s->text[i] : ELLIPSIS[i - kept]) - OIC_FONT_FIRST];
        for (int c = 0; c < OIC_GLYPH_W; c++) for (int r = 0; r < OIC_GLYPH_H; r++)
            if (glyph[c] & 1u << r) fill(b, x + i * cell + c * w->scale, w->y + r * w->scale, w->scale, w->scale, s->color);
    }
}
static void draw_icon(const band_t *b, const oic_widget_t *w, const state_t *s) {
    for (int r = 0; r < OIC_ICON_SIDE; r++) for (int c = 0; c < OIC_ICON_SIDE; c++)
        if (w->icon[r] & 0x80u >> c) fill(b, w->x + c * w->scale, w->y + r * w->scale, w->scale, w->scale, s->color);
}
/* Un trait continu : chaque colonne va de la hauteur de la précédente à la sienne. */
static void draw_graph(const band_t *b, const oic_widget_t *w, const state_t *s) {
    int before = HOLE;
    for (int i = 0; i < w->w; i++) {
        const int height = s->columns[(s->head + i) % w->w], from = before == HOLE ? height : before;
        before = height;
        if (height == HOLE) continue;
        const int low = height < from ? height : from, high = height < from ? from : height;
        fill(b, w->x + i, w->y + w->h - 1 - high, 1, high - low + 1, s->color);
    }
}
/* Dans le sens de la longueur : une barre couchée se remplit de gauche à droite, une barre debout de bas en haut. */
static void draw_bar(const band_t *b, const oic_widget_t *w, const state_t *s) {
    fill(b, w->x, w->y, w->w, w->h, TRACK);
    if (absent(s->level)) return;
    const int full = (int)(s->level * (float)(w->w >= w->h ? w->w : w->h) + 0.5f);
    if (w->w >= w->h) fill(b, w->x, w->y, full, w->h, s->color);
    else fill(b, w->x, w->y + w->h - full, w->w, full, s->color);
}
/* Un demi-cadran, de gauche à droite, aussi grand que sa place le permet, posé en bas et centré. */
static void draw_gauge(const band_t *b, const oic_widget_t *w, const state_t *s) {
    const float half = (float)w->w / 2, r = half < (float)w->h ? half : (float)w->h, inside = r * 0.7f;
    const float cx = (float)w->x + (float)w->w / 2, base = (float)(w->y + w->h);
    const float t = absent(s->level) ? 0 : s->level, ty = sin_pi(t), tx = t < 0.5f ? -sin_pi(0.5f - t) : sin_pi(t - 0.5f);
    const int from = w->y > b->top ? w->y : b->top, to = w->y + w->h < b->top + b->rows ? w->y + w->h : b->top + b->rows;
    for (int y = from; y < to; y++) for (int x = w->x; x < w->x + w->w; x++) {
        const float dx = (float)x + 0.5f - cx, dy = base - (float)y - 0.5f, d2 = dx * dx + dy * dy;
        if (d2 > r * r || d2 < inside * inside) continue;
        fill(b, x, y, 1, 1, s->level > 0 && tx * dy - ty * dx >= 0 ? s->color : TRACK);
    }
}
/* L'entité dit l'ouverture : 1, la fenêtre est dégagée. Sans valeur, le cadre est vide. */
static void draw_shutter(const band_t *b, const oic_widget_t *w, const state_t *s) {
    fill(b, w->x, w->y, w->w, w->h, FRAME);
    fill(b, w->x + 1, w->y + 1, w->w - 2, w->h - 2, SKY);
    const int cover = absent(s->level) ? 0 : (int)((1 - s->level) * (float)(w->h - 2) + 0.5f);
    for (int i = 0; i < cover; i++) fill(b, w->x + 1, w->y + 1 + i, w->w - 2, 1, i % SLAT_PITCH == SLAT_PITCH - 1 ? SLAT_GAP : SLAT);
}

void oic_view_render(const oic_view_t *view, uint16_t y, uint16_t rows, uint8_t *rgb565_be) {
    const band_t b = { rgb565_be, view->screen->width, y, rows };
    memset(rgb565_be, 0, 2u * view->screen->width * rows);
    for (size_t i = 0; i < view->screen->count; i++) {
        const oic_widget_t *w = &view->screen->widgets[i];
        const state_t *s = &view->at[i];
        if (!s->shown) continue;
        switch (w->type) {
        case OIC_WIDGET_TEXT:    draw_text(&b, w, s); break;
        case OIC_WIDGET_GRAPH:   draw_graph(&b, w, s); break;
        case OIC_WIDGET_GAUGE:   draw_gauge(&b, w, s); break;
        case OIC_WIDGET_BAR:     draw_bar(&b, w, s); break;
        case OIC_WIDGET_SHUTTER: draw_shutter(&b, w, s); break;
        case OIC_WIDGET_ICON:    draw_icon(&b, w, s); break;
        case OIC_WIDGET_BOX:     fill(&b, w->x, w->y, w->w, w->h, s->color); break;
        }
    }
}
