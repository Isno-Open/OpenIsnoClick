/* Voir oic_ha.h. */
#include "oic_ha.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLICK_PREFIX "click."

void oic_json_raw(oic_json_t *j, const char *text) {
    const size_t n = strlen(text);
    if (j->used + n < j->cap) memcpy(j->out + j->used, text, n + 1);
    j->used += n;
}
void oic_json_str(oic_json_t *j, const char *text) {
    char one[8];
    oic_json_raw(j, "\"");
    for (; *text; text++) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\') snprintf(one, sizeof one, "\\%c", c);
        else if (c < 0x20) snprintf(one, sizeof one, "\\u%04x", c);
        else snprintf(one, sizeof one, "%c", c);
        oic_json_raw(j, one);
    }
    oic_json_raw(j, "\"");
}
void oic_json_field(oic_json_t *j, const char *key, const char *value) {
    if (j->used && j->used < j->cap && !strchr("{[,", j->out[j->used - 1])) oic_json_raw(j, ",");
    oic_json_str(j, key);
    oic_json_raw(j, ":");
    oic_json_str(j, value);
}
bool oic_json_ok(const oic_json_t *j) { return j->used < j->cap; }

void oic_slug(const char *name, char *out, size_t cap) {
    const size_t n = sizeof CLICK_PREFIX - 1;
    snprintf(out, cap, "%s", strncmp(name, CLICK_PREFIX, n) == 0 ? name + n : name);
    for (char *c = out; *c; c++) if (*c == '.') *c = '_';
}
#define ON  "ON"
#define OFF "OFF"
void oic_value_text(const oic_measure_t *m, char *out, size_t cap) {
    if (m->kind == OIC_KIND_SWITCH) snprintf(out, cap, "%s", m->value != 0 ? ON : OFF);
    else snprintf(out, cap, "%.*f", oic_takes_orders(m->kind) ? 0 : m->precision, (double)m->value);
}

const char *oic_ha_component(uint32_t kind) {
    return kind == OIC_KIND_SWITCH ? "switch" : kind == OIC_KIND_LEVEL ? "number" : kind == OIC_KIND_LIGHT ? "light" : "sensor";
}
static bool fits(int n, size_t cap) { return n > 0 && (size_t)n < cap; }
bool oic_ha_topic(const oic_box_t *box, const char *slug, char *out, size_t cap) {
    return fits(snprintf(out, cap, "%s/click/%s", box->base, slug ? slug : "status"), cap);
}
bool oic_ha_config_topic(const oic_box_t *box, const char *component, const char *slug, char *out, size_t cap) {
    return fits(snprintf(out, cap, "homeassistant/%s/%s_click_%s/config", component, box->uid, slug), cap);
}
#define ORDER "/set"
bool oic_ha_order_topic(const oic_box_t *box, const char *slug, char *out, size_t cap) {
    return fits(snprintf(out, cap, "%s/click/%s" ORDER, box->base, slug), cap);
}
bool oic_ha_order_slug(const oic_box_t *box, const char *topic, size_t len, char *slug, size_t cap) {
    char start[OIC_TOPIC_MAX];
    const size_t tail = sizeof ORDER - 1;
    if (!oic_ha_topic(box, "", start, sizeof start)) return false;
    const size_t head = strlen(start);
    if (len <= head + tail || memcmp(topic, start, head) != 0 || memcmp(topic + len - tail, ORDER, tail) != 0) return false;
    const size_t n = len - head - tail;
    if (n >= cap || memchr(topic + head, '/', n)) return false;
    memcpy(slug, topic + head, n);
    slug[n] = 0;
    return true;
}
bool oic_ha_order_value(uint32_t kind, const char *data, size_t len, float *value) {
    char text[16], *end;
    if (!oic_takes_orders(kind) || !len || len >= sizeof text) return false;
    memcpy(text, data, len);
    text[len] = 0;
    const float full = kind == OIC_KIND_SWITCH ? 1 : 100;
    if (strcmp(text, ON) == 0) { *value = full; return true; }
    if (strcmp(text, OFF) == 0) { *value = 0; return true; }
    const float v = strtof(text, &end);
    if (end == text || *end || !(v >= 0 && v <= full) || (kind == OIC_KIND_SWITCH && v != 0 && v != 1)) return false;
    *value = v;
    return true;
}

bool oic_ha_config(const oic_box_t *box, const char *click_name, const char *click_mpn, const oic_measure_t *m, char *out, size_t cap) {
    char topic[OIC_TOPIC_MAX], status[OIC_TOPIC_MAX], uid[OIC_TOPIC_MAX], device[OIC_TOPIC_MAX], name[OIC_TOPIC_MAX];
    oic_json_t j = { out, cap, 0 };
    if (!oic_ha_topic(box, m->slug, topic, sizeof topic) || !oic_ha_topic(box, NULL, status, sizeof status)) return false;
    snprintf(uid, sizeof uid, "%s_click_%s", box->uid, m->slug);
    snprintf(device, sizeof device, "%s_click", box->uid);
    snprintf(name, sizeof name, "%s, %s", box->label, click_name);
    oic_json_raw(&j, "{");
    oic_json_field(&j, "name", m->label);
    oic_json_field(&j, "unique_id", uid);
    oic_json_field(&j, "object_id", uid);
    oic_json_field(&j, "state_topic", topic);
    if (m->device_class[0]) oic_json_field(&j, "device_class", m->device_class);
    if (m->state_class[0]) oic_json_field(&j, "state_class", m->state_class);
    if (m->unit[0]) oic_json_field(&j, "unit_of_measurement", m->unit);
    if (m->category) oic_json_field(&j, "entity_category", m->category == OIC_CATEGORY_CONFIG ? "config" : "diagnostic");
    if (oic_takes_orders(m->kind)) {
        char order[OIC_TOPIC_MAX];
        if (!oic_ha_order_topic(box, m->slug, order, sizeof order)) return false;
        oic_json_field(&j, "command_topic", order);
        if (m->kind == OIC_KIND_LEVEL) oic_json_raw(&j, ",\"min\":0,\"max\":100");
        if (m->kind == OIC_KIND_LIGHT) {   /* un seul nombre dit tout : 0 éteinte, sinon la luminosité */
            oic_json_field(&j, "on_command_type", "brightness");
            oic_json_field(&j, "brightness_command_topic", order);
            oic_json_field(&j, "brightness_state_topic", topic);
            oic_json_raw(&j, ",\"brightness_scale\":100");
            oic_json_field(&j, "state_value_template", "{{ 'ON' if value | float(0) > 0 else 'OFF' }}");
        }
    }
    oic_json_field(&j, "availability_mode", "all");   /* online, offline : les valeurs par défaut de Home Assistant */
    oic_json_raw(&j, ",\"availability\":[{");
    oic_json_field(&j, "topic", box->availability);
    oic_json_raw(&j, "},{");
    oic_json_field(&j, "topic", status);
    oic_json_raw(&j, "}],\"device\":{\"identifiers\":[");
    oic_json_str(&j, device);
    oic_json_raw(&j, "]");
    oic_json_field(&j, "name", name);
    oic_json_field(&j, "manufacturer", "MikroElektronika");
    oic_json_field(&j, "model", click_name);
    oic_json_field(&j, "model_id", click_mpn);
    oic_json_field(&j, "via_device", box->via_device);
    oic_json_raw(&j, "}}");
    return oic_json_ok(&j);
}

bool oic_list_next(const char **at, char *slug, size_t cap) {
    while (**at) {
        const size_t n = strcspn(*at, ",");
        const char *start = *at;
        *at += n + (start[n] == ',');
        if (!n || n >= cap) continue;
        memcpy(slug, start, n);
        slug[n] = 0;
        return true;
    }
    return false;
}
bool oic_list_has(const char *list, const char *slug) {
    char one[OIC_ITEM_MAX];
    while (oic_list_next(&list, one, sizeof one)) if (strcmp(one, slug) == 0) return true;
    return false;
}
bool oic_list_add(char *list, size_t cap, const char *slug) {
    const size_t used = strlen(list);
    if (oic_list_has(list, slug)) return true;
    if (used + (used > 0) + strlen(slug) >= cap) return false;
    snprintf(list + used, cap - used, "%s%s", used ? "," : "", slug);
    return true;
}
bool oic_item(uint32_t kind, const char *slug, char *out, size_t cap) { return fits(snprintf(out, cap, "%s/%s", oic_ha_component(kind), slug), cap); }
char *oic_item_split(char *item) {
    char *slash = strchr(item, '/');
    if (!slash) return NULL;
    *slash = 0;
    return slash + 1;
}
void oic_list_upgrade(const char *stored, char *list, size_t cap) {
    char one[OIC_ITEM_MAX], item[OIC_ITEM_MAX];
    list[0] = 0;
    while (oic_list_next(&stored, one, sizeof one)) {
        if (strchr(one, '/')) oic_list_add(list, cap, one);
        else if (oic_item(OIC_KIND_NUMBER, one, item, sizeof item)) oic_list_add(list, cap, item);
    }
}

bool oic_setting_get(const char *list, const char *slug, float *value) {
    char one[OIC_SLUG_MAX + 4];
    const size_t n = strlen(slug);
    while (oic_list_next(&list, one, sizeof one)) {
        if (strncmp(one, slug, n) != 0 || one[n] != '=') continue;
        return oic_ha_order_value(OIC_KIND_LEVEL, one + n + 1, strlen(one + n + 1), value);
    }
    return false;
}
bool oic_setting_put(const char *list, const char *slug, float value, char *out, size_t cap) {
    char one[OIC_SLUG_MAX + 4];
    const size_t n = strlen(slug);
    out[0] = 0;
    while (oic_list_next(&list, one, sizeof one))
        if ((strncmp(one, slug, n) != 0 || one[n] != '=') && !oic_list_add(out, cap, one)) return false;
    return fits(snprintf(one, sizeof one, "%s=%.0f", slug, (double)value), sizeof one) && oic_list_add(out, cap, one);
}
