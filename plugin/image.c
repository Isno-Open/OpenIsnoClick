/* La tête de l'image d'un pilote. OIC_ID et OIC_VERSION viennent de la déclaration (tools/build_plugin.py). */
#include "oic_plugin.h"

extern const char _image_size, _ram_src, _ram_addr, _ram_init, _ram_total;
const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);

__attribute__((section(".oic_image"), used)) const oic_image_t OIC_IMAGE = {
    OIC_PLUGIN_MAGIC, OIC_PLUGIN_ABI, OIC_CHIP_ESP32S3, (uint32_t)&_image_size, (uint32_t)oic_plugin_entry,
    (uint32_t)&_ram_src, (uint32_t)&_ram_addr, (uint32_t)&_ram_init, (uint32_t)&_ram_total, OIC_ID, OIC_VERSION,
};
