/* Voir oic_ha.h. */
#include "oic_ha.h"

#include <stdio.h>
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
void oic_value_text(const oic_measure_t *m, char *out, size_t cap) { snprintf(out, cap, "%.*f", m->precision, (double)m->value); }

static bool fits(int n, size_t cap) { return n > 0 && (size_t)n < cap; }
bool oic_ha_topic(const oic_box_t *box, const char *slug, char *out, size_t cap) {
    return fits(snprintf(out, cap, "%s/click/%s", box->base, slug ? slug : "status"), cap);
}
bool oic_ha_config_topic(const oic_box_t *box, const char *slug, char *out, size_t cap) {
    return fits(snprintf(out, cap, "homeassistant/sensor/%s_click_%s/config", box->uid, slug), cap);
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
    if (m->diagnostic) oic_json_field(&j, "entity_category", "diagnostic");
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
    char one[OIC_SLUG_MAX];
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
