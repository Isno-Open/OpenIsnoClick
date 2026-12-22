# Témoins de mutation de ambient6-click, lus par run.sh : chaque ligne casse le pilote, l'essai doit le voir.
f=clicks/ambient6-click.c
mutate "ancienne résolution" $f "0.0042f" "0.0036f"
mutate "sans correction" $f "if (STEPS[step].corrected) x" "if (0) x"
mutate "sans borne haute" $f "x > AMBIENT6_LUX_MAX ?" "0 ?"
mutate "jamais plus sensible" $f "counts <= COUNTS_LOW &&" "0 &&"
mutate "jamais moins sensible" $f "counts > COUNTS_HIGH &&" "0 &&"
mutate "une autre puce acceptée" $f "|| (id[0] | id[1] << 8) != DEVICE_ID" ""
mutate "lue trop tôt" $f "CLOCK_TOLERANCE_PCT 30" "CLOCK_TOLERANCE_PCT 25"
mutate "ne dort jamais" $f "    sleep_chip();   /* entre" "    /* entre"
mutate "panne de mise en veille ignorée" $f "    sleep_chip();   /* entre deux lectures, la puce dort */
    return !mikrosdk_failed();" "    sleep_chip();   /* entre deux lectures, la puce dort */
    return true;"
mutate "passerelle : erreur du bus oubliée" plugin/mikrosdk/mikrosdk.c "if (!ok) s_failed = true;" ""
