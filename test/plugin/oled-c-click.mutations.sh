# Témoins de mutation de oled-c-click, lus par run.sh : chaque ligne casse le pilote, l'essai doit le voir.
f=clicks/oled-c-click.c
mutate "colonne décalée" $f "OLEDC_COL_OFF + x)," "x),"
mutate "zone hors de l'écran" $f "x + w > OLEDC_SCREEN_WIDTH ||" ""
mutate "R/W haut" $f "digital_out_low(&s_click.rw);" "digital_out_high(&s_click.rw);"
mutate "points envoyés en commande" $f "    digital_out_high(&s_click.dc);" "    digital_out_low(&s_click.dc);"
mutate "0 % n'éteint pas" $f "    if (percent) {" "    if (1) {"
mutate "panne ignorée" $f "    spi_master_deselect_device(s_click.chip_select);
    return !mikrosdk_failed();" "    spi_master_deselect_device(s_click.chip_select);
    return true;"
mutate "dalle alimentée à l'arrêt" $f "    oledc_enable(&s_click, 0);" ""
mutate "passerelle : sélection à l'envers" plugin/mikrosdk/mikrosdk.c "drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_HIGH);" "drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_LOW);"
