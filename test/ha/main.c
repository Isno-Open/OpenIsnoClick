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
    CHECK(oic_ha_config_topic(&box, m.slug, topic, sizeof topic), "découverte");
    SAME(topic, "homeassistant/sensor/openprofalux_salon_click_illuminance/config");
    CHECK(!oic_ha_topic(&box, m.slug, small, sizeof small) && !oic_ha_config_topic(&box, m.slug, small, sizeof small), "topic coupé accepté");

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
    const oic_measure_t plain = { .slug = "qvar", .label = "Dit \"q\"\\\n", .diagnostic = true };
    CHECK(oic_ha_config(&box, "X", "MIKROE-1", &plain, config, sizeof config), "annonce");
    CHECK(!strstr(config, "device_class") && !strstr(config, "unit_of") && !strstr(config, "state_class") && strstr(config, "\"entity_category\":\"diagnostic\""), "%s", config);
    CHECK(strstr(config, "\"name\":\"Dit \\\"q\\\"\\\\\\u000a\""), "%s", config);

    oic_value_text(&m, text, sizeof text);
    SAME(text, "413");
    m.precision = 2; m.value = -12.345f;
    oic_value_text(&m, text, sizeof text);
    SAME(text, "-12.35");

    char list[24] = "", slug[OIC_SLUG_MAX];
    CHECK(!oic_list_has(list, "a") && oic_list_add(list, sizeof list, "temperature") && oic_list_add(list, sizeof list, "humidity"), "liste");
    CHECK(oic_list_add(list, sizeof list, "humidity"), "déjà là");
    SAME(list, "temperature,humidity");
    CHECK(oic_list_has(list, "temperature") && oic_list_has(list, "humidity") && !oic_list_has(list, "temp") && !oic_list_has(list, "humidity2"), "recherche");
    CHECK(!oic_list_add(list, sizeof list, "pressure"), "liste pleine");
    SAME(list, "temperature,humidity");
    const char *at = list;
    CHECK(oic_list_next(&at, slug, sizeof slug) && !strcmp(slug, "temperature") && oic_list_next(&at, slug, sizeof slug) && !strcmp(slug, "humidity") && !oic_list_next(&at, slug, sizeof slug), "parcours");
    if (!s_fail) puts("Home Assistant : OK");
    return s_fail;
}
