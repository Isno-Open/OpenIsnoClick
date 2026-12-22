/* OLED C Click : le pilote officiel de MikroE règle la dalle, sans une ligne modifiée ; ici, la vue commune à tous
 * les écrans (oic_plugin_t) : une zone, ses points, la luminosité. Ce qui s'affiche se décide dans le firmware. */
#include "oledc.h"

#define SPI_HZ         6000000   /* manifeste Click ID de MikroE */
#define CONTRAST_BASE  0xC0      /* contraste maître : 4 bits utiles, les autres comme le réglage officiel (CFh) */
#define CONTRAST_STEPS 15

static oledc_t s_click;

static bool start(void) {
    oledc_cfg_t cfg;
    oledc_cfg_setup(&cfg);
    OLEDC_MAP_MIKROBUS(cfg, 1);
    cfg.spi_speed = SPI_HZ;
    mikrosdk_failed();   /* un échec d'avant ne compte pas */
    if (oledc_init(&s_click, &cfg) != OLEDC_OK) return false;
    digital_out_low(&s_click.rw);   /* « R/W# must be connected to VSS » en mode série (fiche SSD1351, rév. 1.3) */
    oledc_default_cfg(&s_click);    /* met sous tension, remet à zéro, règle, efface */
    return !mikrosdk_failed();
}

static void stop(void) {
    oledc_more_arg_commands(&s_click, OLEDC_SLEEP_ON, NULL, 0);
    oledc_enable(&s_click, 0);
}

static bool window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    if (!w || !h || x + w > OLEDC_SCREEN_WIDTH || y + h > OLEDC_SCREEN_HEIGHT) return false;
    uint8_t cols[2] = { (uint8_t)(OLEDC_COL_OFF + x), (uint8_t)(OLEDC_COL_OFF + x + w - 1) };
    uint8_t rows[2] = { (uint8_t)(OLEDC_ROW_OFF + y), (uint8_t)(OLEDC_ROW_OFF + y + h - 1) };
    oledc_more_arg_commands(&s_click, OLEDC_SET_COL_ADDRESS, cols, sizeof cols);
    oledc_more_arg_commands(&s_click, OLEDC_SET_ROW_ADDRESS, rows, sizeof rows);
    oledc_more_arg_commands(&s_click, OLEDC_WRITE_RAM, NULL, 0);   /* les points qui suivent vont dans la zone */
    return !mikrosdk_failed();
}

/* D'un seul envoi : la fonction officielle envoie octet par octet, trop lent pour une image. */
static bool pixels(const uint8_t *rgb565_be, size_t len) {
    spi_master_select_device(s_click.chip_select);
    digital_out_high(&s_click.dc);
    spi_master_write(&s_click.spi, (uint8_t *)rgb565_be, len);
    spi_master_deselect_device(s_click.chip_select);
    return !mikrosdk_failed();
}

static bool brightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    if (percent) {
        oledc_one_arg_commands(&s_click, OLEDC_MASTER_CONTRAST, (uint8_t)(CONTRAST_BASE | (percent * CONTRAST_STEPS + 50) / 100));
        oledc_more_arg_commands(&s_click, OLEDC_SLEEP_OFF, NULL, 0);
    } else {
        oledc_more_arg_commands(&s_click, OLEDC_SLEEP_ON, NULL, 0);
    }
    return !mikrosdk_failed();
}

static const oic_plugin_t PLUGIN = { .kind = OIC_KIND_DISPLAY, .start = start, .stop = stop, .window = window, .pixels = pixels, .brightness = brightness };

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host) {
    mikrosdk_begin(host);
    return &PLUGIN;
}
