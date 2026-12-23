/* Ce qu'une Click dit à Home Assistant et à l'interface (oic_ha.c), sur PC. */
#include <stdio.h>
#include <string.h>

#include "oic_ha.h"

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
#define SAME(got, want) CHECK(strcmp(got, want) == 0, "\n  %s\nattendu\n  %s", got, want)

int main(void) {
    const oic_box_t box = { "openprofalux/salon", "openprofalux/salon/status", "openprofalux_salon", "openprofalux", "Salon" };
    oic_measure_t m = { .label = "Luminosité", .unit = "lx", .device_class = "illuminance", .state_class = "measurement", .precision = 0, .value = 412.6f };
    char topic[OIC_TOPIC_MAX], config[OIC_CONFIG_MAX], text[OIC_TEXT_MAX], small[20];
    oic_slug("click.light.level", m.slug, sizeof m.slug);
    SAME(m.slug, "light_level");
    oic_slug("click.illuminance", m.slug, sizeof m.slug);
    SAME(m.slug, "illuminance");
    CHECK(oic_ha_topic(&box, m.slug, topic, sizeof topic), "topic");
    SAME(topic, "openprofalux/salon/click/illuminance");
    CHECK(oic_ha_topic(&box, NULL, topic, sizeof topic), "état");
    SAME(topic, "openprofalux/salon/click/status");
    CHECK(oic_ha_config_topic(&box, oic_ha_component(m.kind), m.slug, topic, sizeof topic), "découverte");
    SAME(topic, "homeassistant/sensor/openprofalux_salon_click_illuminance/config");
    CHECK(!oic_ha_topic(&box, m.slug, small, sizeof small) && !oic_ha_config_topic(&box, "sensor", m.slug, small, sizeof small), "topic coupé accepté");

    CHECK(oic_ha_config(&box, "Ambient 6 Click", "MIKROE-3444", &m, config, sizeof config), "annonce");
    SAME(config, "{\"name\":\"Luminosité\",\"unique_id\":\"openprofalux_salon_click_illuminance\",\"object_id\":\"openprofalux_salon_click_illuminance\","
                 "\"state_topic\":\"openprofalux/salon/click/illuminance\",\"device_class\":\"illuminance\",\"state_class\":\"measurement\",\"unit_of_measurement\":\"lx\","
                 "\"availability_mode\":\"all\",\"availability\":[{\"topic\":\"openprofalux/salon/status\"},{\"topic\":\"openprofalux/salon/click/status\"}],"
                 "\"device\":{\"identifiers\":[\"openprofalux_salon_click\"],\"name\":\"Salon, Ambient 6 Click\",\"manufacturer\":\"MikroElektronika\","
                 "\"model\":\"Ambient 6 Click\",\"model_id\":\"MIKROE-3444\",\"via_device\":\"openprofalux\"}}");
    const size_t whole = strlen(config);
    CHECK(!oic_ha_config(&box, "Ambient 6 Click", "MIKROE-3444", &m, config, whole), "annonce coupée acceptée");
    CHECK(oic_ha_config(&box, "Ambient 6 Click", "MIKROE-3444", &m, config, whole + 1), "la place exacte suffit");
    /* Une mesure sans classe ni unité : les champs sont absents, pas vides (Home Assistant les refuserait). */
    const oic_measure_t plain = { .slug = "qvar", .label = "Dit \"q\"\\\n", .category = OIC_CATEGORY_DIAGNOSTIC };
    CHECK(oic_ha_config(&box, "X", "MIKROE-1", &plain, config, sizeof config), "annonce");
    CHECK(!strstr(config, "device_class") && !strstr(config, "unit_of") && !strstr(config, "state_class") && strstr(config, "\"entity_category\":\"diagnostic\""), "%s", config);
    CHECK(strstr(config, "\"name\":\"Dit \\\"q\\\"\\\\\\u000a\""), "%s", config);

    oic_value_text(&m, text, sizeof text);
    SAME(text, "413");
    m.precision = 2; m.value = -12.345f;
    oic_value_text(&m, text, sizeof text);
    SAME(text, "-12.35");

    /* Les ordres : ce que Home Assistant envoie, et ce qu'on lui en dit. */
    oic_measure_t relay = { .slug = "relay_1", .label = "Relais 1", .kind = OIC_KIND_SWITCH, .value = 1 };
    CHECK(oic_ha_config(&box, "Relay Click", "MIKROE-3", &relay, config, sizeof config), "annonce");
    CHECK(strstr(config, "\"command_topic\":\"openprofalux/salon/click/relay_1/set\"") && !strstr(config, "brightness"), "%s", config);
    SAME(oic_ha_component(relay.kind), "switch");
    oic_value_text(&relay, text, sizeof text);
    SAME(text, "ON");
    relay.value = 0;
    oic_value_text(&relay, text, sizeof text);
    SAME(text, "OFF");
    oic_measure_t light = { .slug = "light", .label = "Lumière", .kind = OIC_KIND_LIGHT, .value = 60 };
    CHECK(oic_ha_config(&box, "X", "MIKROE-4", &light, config, sizeof config), "annonce");
    CHECK(strstr(config, "\"brightness_scale\":100") && strstr(config, "\"on_command_type\":\"brightness\"") && strstr(config, "state_value_template"), "%s", config);
    SAME(oic_ha_component(light.kind), "light");
    oic_value_text(&light, text, sizeof text);
    SAME(text, "60");
    light.kind = OIC_KIND_LEVEL;
    CHECK(oic_ha_config(&box, "X", "MIKROE-4", &light, config, sizeof config) && strstr(config, "\"min\":0,\"max\":100"), "%s", config);
    SAME(oic_ha_component(light.kind), "number");
    /* Tous les noms à leur longueur la plus grande : l'annonce tient. */
    oic_box_t wide;
    oic_measure_t long_light = { .kind = OIC_KIND_LIGHT };
    char click[40], mpn[24];
#define FILL(field) (memset(field, 'a', sizeof field - 1), field[sizeof field - 1] = 0)
    FILL(wide.base); FILL(wide.availability); FILL(wide.uid); FILL(wide.via_device); FILL(wide.label); FILL(click); FILL(mpn);
    FILL(long_light.slug); FILL(long_light.label);
    CHECK(oic_ha_config(&wide, click, mpn, &long_light, config, sizeof config), "la plus longue annonce ne tient pas");

    char item[OIC_ITEM_MAX], tiny[8] = "";
    CHECK(oic_item(relay.kind, relay.slug, item, sizeof item), "élément");
    SAME(item, "switch/relay_1");
    const char *part = oic_item_split(item);
    CHECK(part && !strcmp(part, "relay_1") && !strcmp(item, "switch"), "coupe");
    CHECK(!oic_item_split(tiny) && !oic_item(relay.kind, relay.slug, tiny, sizeof tiny), "élément sans barre, ou trop long");
    CHECK(oic_item(OIC_KIND_NUMBER, "abcdefghijklmnopqrstuvw", item, sizeof item), "le plus long nom tient");
    static const struct { const char *topic, *slug; } TOPICS[] = {
        { "openprofalux/salon/click/relay_1/set", "relay_1" }, { "openprofalux/salon/click/relay_1", NULL }, { "openprofalux/salon/click//set", NULL },
        { "openprofalux/salon2/click/relay_1/set", NULL }, { "openprofalux/bureau/click/relay_1/set", NULL }, { "openprofalux/sejou/click/relay_1/set", NULL }, { "openprofalux/salon/click/a/b/set", NULL }, { "openprofalux/salon/click/abcdefghijklmnopqrstuvwxyz/set", NULL },
    };
    for (size_t i = 0; i < sizeof TOPICS / sizeof TOPICS[0]; i++) {
        char got[OIC_SLUG_MAX] = "";
        const bool ok = oic_ha_order_slug(&box, TOPICS[i].topic, strlen(TOPICS[i].topic), got, sizeof got);
        CHECK(ok == (TOPICS[i].slug != NULL) && (!ok || strcmp(got, TOPICS[i].slug) == 0), "%s donne %d %s", TOPICS[i].topic, ok, got);
    }
    static const struct { uint32_t kind; const char *data; float want; } VALUES[] = {   /* -1 : refusé */
        { OIC_KIND_SWITCH, "ON", 1 }, { OIC_KIND_SWITCH, "OFF", 0 }, { OIC_KIND_SWITCH, "1", 1 }, { OIC_KIND_SWITCH, "0.5", -1 }, { OIC_KIND_SWITCH, "2", -1 }, { OIC_KIND_SWITCH, "on", -1 },
        { OIC_KIND_LIGHT, "ON", 100 }, { OIC_KIND_LIGHT, "37", 37 }, { OIC_KIND_LIGHT, "101", -1 }, { OIC_KIND_LIGHT, "-1", -1 }, { OIC_KIND_LIGHT, "nan", -1 }, { OIC_KIND_LIGHT, "12abc", -1 },
        { OIC_KIND_LEVEL, "", -1 }, { OIC_KIND_LEVEL, "0000000000000000000001", -1 }, { OIC_KIND_NUMBER, "1", -1 },
    };
    for (size_t i = 0; i < sizeof VALUES / sizeof VALUES[0]; i++) {
        float v = -1;
        const bool ok = oic_ha_order_value(VALUES[i].kind, VALUES[i].data, strlen(VALUES[i].data), &v);
        CHECK(ok == (VALUES[i].want >= 0) && (!ok || v == VALUES[i].want), "« %s » donne %d %g", VALUES[i].data, ok, (double)v);
    }

    char list[24] = "", slug[OIC_SLUG_MAX];
    CHECK(!oic_list_has(list, "a") && oic_list_add(list, sizeof list, "temperature") && oic_list_add(list, sizeof list, "humidity"), "liste");
    CHECK(oic_list_add(list, sizeof list, "humidity"), "déjà là");
    SAME(list, "temperature,humidity");
    CHECK(oic_list_has(list, "temperature") && oic_list_has(list, "humidity") && !oic_list_has(list, "temp") && !oic_list_has(list, "humidity2"), "recherche");
    CHECK(!oic_list_add(list, sizeof list, "pressure"), "liste pleine");
    SAME(list, "temperature,humidity");
    const char *at = list;
    CHECK(oic_list_next(&at, slug, sizeof slug) && !strcmp(slug, "temperature") && oic_list_next(&at, slug, sizeof slug) && !strcmp(slug, "humidity") && !oic_list_next(&at, slug, sizeof slug), "parcours");
    char upgraded[64];
    oic_list_upgrade("humidity,switch/relay_1,sensor/humidity,temperature", upgraded, sizeof upgraded);
    SAME(upgraded, "sensor/humidity,switch/relay_1,sensor/temperature");
    /* Un réglage d'écran : un nombre avec son unité, rangé dans la configuration de l'appareil. */
    const oic_measure_t after = { .slug = "off_after", .label = "Éteindre après", .unit = "min", .kind = OIC_KIND_LEVEL, .category = OIC_CATEGORY_CONFIG, .value = 10 };
    CHECK(oic_ha_config(&box, "OLED C Click", "MIKROE-1585", &after, config, sizeof config), "annonce");
    CHECK(strstr(config, "\"entity_category\":\"config\"") && strstr(config, "\"unit_of_measurement\":\"min\"") && strstr(config, "\"min\":0,\"max\":100"), "%s", config);
    char kept[64], next[64];
    float v = -1;
    CHECK(!oic_setting_get("", "screen", &v) && oic_setting_put("", "screen", 60, kept, sizeof kept), "premier réglage");
    CHECK(oic_setting_put(kept, "off_after", 0, next, sizeof next) && oic_setting_put(next, "screen", 7, kept, sizeof kept), "un autre, puis le premier changé");
    SAME(kept, "off_after=0,screen=7");
    CHECK(oic_setting_get(kept, "screen", &v) && v == 7 && oic_setting_get(kept, "off_after", &v) && v == 0, "relus");
    CHECK(!oic_setting_get(kept, "off", &v) && !oic_setting_get("screen=abc", "screen", &v) && !oic_setting_get("screen=400", "screen", &v), "ni confondu, ni pris abîmé");
    CHECK(!oic_setting_put(kept, "dim_after", 5, next, 24), "coupé");
    if (!s_fail) puts("Home Assistant : OK");
    return s_fail;
}
