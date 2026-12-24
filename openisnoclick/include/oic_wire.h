#pragma once
/* Le fil 1-Wire de ClickID, sur les broches RST et CS du mikroBUS. */
#include "oic_clickid.h"

/* Demande à la Click qui elle est. À n'appeler que si aucun pilote ne s'en sert : RST est tenue à 0 pendant la lecture
 * (60 ms environ), puis relâchée. ⚠️ Rien n'est envoyé si la broche CS n'est pas tirée vers le haut par la Click : sur une
 * carte relais, CS commande un relais et reste basse, le doute ne doit rien faire coller. */
bool oic_wire_identify(int rst_gpio, int cs_gpio, oic_clickid_t *out);
