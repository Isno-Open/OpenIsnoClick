/* Le C engendré compile sans avertissement et dit ce que les déclarations disent. */
#include <assert.h>
#include <string.h>
#include "oic.h"

static const oic_entity_t *find(const char *name) {
    for (size_t i = 0; i < OIC_FIRMWARE_ENTITY_COUNT; i++)
        if (strcmp(OIC_FIRMWARE_ENTITIES[i].name, name) == 0) return &OIC_FIRMWARE_ENTITIES[i];
    return NULL;
}

/* Par son nom, jamais par sa place : une Click de plus ne change rien ici. */
static const oic_click_t *click(const char *id) {
    for (size_t i = 0; i < OIC_CLICK_COUNT; i++)
        if (strcmp(OIC_CLICKS[i].id, id) == 0) return &OIC_CLICKS[i];
    return NULL;
}

int main(void) {
    const oic_entity_t *rssi = find("radio.868.rssi");
    assert(rssi && rssi->cls == OIC_CLASS_SIGNAL_STRENGTH && strcmp(rssi->unit, "dBm") == 0);
    assert(find("radio.433.rssi") && !find("radio.{band}.rssi") && find("shutter.{id}.opening"));
    assert(find("room.alarm")->kind == OIC_KIND_BINARY && find("room.alarm")->cls == OIC_CLASS_PROBLEM);
    assert(OIC_INPUT_COUNT == 1 && OIC_INPUTS[0].cls == OIC_CLASS_ILLUMINANCE);
    const oic_click_t *oled = click("oled-c-click");
    assert(oled && oled->width == 96 && oled->height == 96 && !oled->id_mask && !oled->entity_count);
    const oic_click_t *c = click("ambient6-click");
    assert(c && c->i2c_address == 0x10 && c->id_register == 7 && c->id_mask == 0xFFFF && c->id_value == 0xC481 && c->period_s == 30 && c->entity_count == 1);
    assert(strcmp(c->entities[0].name, "click.illuminance") == 0 && strcmp(c->entities[0].unit, "lx") == 0);
    assert(strcmp(c->entities[0].label_fr, "Luminosité") == 0);
    assert(strcmp(OIC_DEVICE_CLASS[OIC_CLASS_ILLUMINANCE], "illuminance") == 0);
    assert(strcmp(c->entities[0].state_class, "measurement") == 0 && !c->entities[0].diagnostic);
    const oic_entity_t *state = find("room.state");
    assert(state->value_count == 2 && strcmp(state->values[0], "idle") == 0 && strcmp(state->values[1], "running") == 0);
    assert(rssi->values == NULL && rssi->value_count == 0);
    const oic_entity_t *hours = find("room.hours.p2");
    assert(hours && strcmp(hours->state_class, "total_increasing") == 0 && strcmp(hours->unit, "h") == 0 && hours->diagnostic);
    assert(strcmp(hours->label_fr, "Heures p2") == 0 && find("room.seen")->kind == OIC_KIND_TIMESTAMP);
    assert(OIC_I2C_SDA == 12 && OIC_I2C_SCL == 13);
    return 0;
}
