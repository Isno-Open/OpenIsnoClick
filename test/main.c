/* Le C engendré compile sans avertissement et dit ce que les déclarations disent. */
#include <assert.h>
#include <string.h>
#include "oic.h"

static const oic_entity_t *find(const char *name) {
    for (size_t i = 0; i < OIC_FIRMWARE_ENTITY_COUNT; i++)
        if (strcmp(OIC_FIRMWARE_ENTITIES[i].name, name) == 0) return &OIC_FIRMWARE_ENTITIES[i];
    return NULL;
}

extern const oic_click_t OIC_CLICK;   /* ambient6-click, engendrée comme pour son pilote */

int main(void) {
    const oic_entity_t *rssi = find("radio.868.rssi");
    assert(rssi && strcmp(rssi->device_class, OIC_CLASS_SIGNAL_STRENGTH) == 0 && strcmp(rssi->unit, "dBm") == 0);
    assert(find("radio.433.rssi") && !find("radio.{band}.rssi") && find("shutter.{id}.opening"));
    assert(find("room.alarm")->kind == OIC_KIND_BINARY && strcmp(find("room.alarm")->device_class, OIC_CLASS_PROBLEM) == 0);
    assert(OIC_INPUT_COUNT == 1 && strcmp(OIC_INPUTS[0].device_class, OIC_CLASS_ILLUMINANCE) == 0);
    const oic_click_t *c = &OIC_CLICK;
    assert(strcmp(c->id, "ambient6-click") == 0 && c->i2c_address == 0x10 && c->id_register == 7 && c->id_mask == 0xFFFF && c->id_value == 0xC481 && c->period_s == 30 && c->entity_count == 1);
    assert(strcmp(c->entities[0].name, "click.illuminance") == 0 && strcmp(c->entities[0].unit, "lx") == 0);
    assert(strcmp(c->entities[0].label_fr, "Luminosité") == 0);
    assert(strcmp(c->entities[0].device_class, OIC_CLASS_ILLUMINANCE) == 0 && c->width == 0);
    assert(strcmp(c->entities[0].state_class, "measurement") == 0 && !c->entities[0].diagnostic);
    const oic_entity_t *state = find("room.state");
    assert(state->value_count == 2 && strcmp(state->values[0], "idle") == 0 && strcmp(state->values[1], "running") == 0);
    assert(rssi->values == NULL && rssi->value_count == 0);
    const oic_entity_t *hours = find("room.hours.p2");
    assert(hours && strcmp(hours->state_class, "total_increasing") == 0 && strcmp(hours->unit, "h") == 0 && hours->diagnostic);
    assert(strcmp(hours->label_fr, "Heures p2") == 0 && find("room.seen")->kind == OIC_KIND_TIMESTAMP);
    assert(OIC_I2C_SDA == 12 && OIC_I2C_SCL == 13);
    const int gpios[] = OIC_PIN_GPIOS;   /* ordre d'oic_pin_t : an rst cs sck miso mosi pwm int rx tx scl sda */
    const int want[] = { 8, 40, 34, 36, 37, 35, 38, 39, -1, -1, 13, 12 };
    assert(sizeof gpios == sizeof want && memcmp(gpios, want, sizeof want) == 0);
    assert(OIC_BOARD_PINS == 0xCFF && OIC_MAX_MA_3V3 == 200 && OIC_MAX_MA_5V == 0);
    return 0;
}
