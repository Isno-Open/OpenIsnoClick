#!/usr/bin/env python3
"""La puce de chaque carte de drivers.json et de relays.json, pour que l'application propose de quoi remplir au lieu d'un champ vide.

    TME_TOKEN=… TME_SECRET=… python3 tools/index_chips.py [<sortie.json>]

La puce et la tension viennent de la description de la carte dans le catalogue de TME (« Click board; prototype board;
VEML7700; lighting sensor; 3.3VDC »). Le fabricant est déduit du début du nom de la puce (MAKERS). C'est une proposition,
et la page le dit : la personne vérifie sur sa carte. Rien de sûr n'en dépend, et une carte absente se remplit à la main.
"""
import base64
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DRIVERS, RELAYS, OUT = (ROOT / "app" / n for n in ("drivers.json", "relays.json", "chips.json"))
API, BATCH, PAUSE_S = "https://api.tme.eu", 40, 0.3

# Le début du nom d'une puce dit sa famille, et la famille son fabricant. Le plus long début qui convient gagne.
MAKERS = {
    "Allegro": ["A13", "AAS"],
    "AKM": ["AK97"],
    "ams OSRAM": ["AS5", "AS6", "AS7", "TCS", "TSL"],
    "Amphenol": ["ZTP"],
    "Analog Devices": ["AD", "LTC", "MAX"],
    "Bosch": ["BM280", "BME", "BMP", "BMA", "BMI"],
    "Broadcom": ["AEAT", "APDS"],
    "Honeywell": ["ABP", "FMA", "HIH", "HSC", "MPR", "SSC"],
    "CIT Relay": ["J10"],
    "Infineon": ["BTS", "CYPD", "KP", "TLE", "TLI"],
    "Lite-On": ["LTR"],
    "Littelfuse": ["LCA"],
    "Melexis": ["MLX"],
    "MEMSIC": ["MMC5"],
    "Microchip": ["AT30", "EMC", "MCP", "MIC", "PAC", "TC"],
    "Monolithic Power Systems": ["MA7", "MAQ"],
    "Murata": ["SCL3", "SCR2"],
    "Nexperia": ["NEH"],
    "NXP": ["KMZ", "LM75", "MPL", "MPXV", "P3T", "PCT"],
    "Omron": ["G6"],
    "onsemi": ["CAT", "NCT", "NIS"],
    "Renesas": ["DA72", "HS3", "HS4", "ISL", "P9025", "ZMOD"],
    "ROHM": ["BH1", "BV2", "BM1", "BU27", "RPR"],
    "ScioSense": ["ENS"],
    "Sensirion": ["SCD", "SFA", "SGP", "SHT", "SHTC", "STS", "SEN5"],
    "SGX Sensortech": ["MiCS"],
    "Skyworks": ["Si47"],
    "Songle": ["SRD"],
    "STMicroelectronics": ["HTS", "IPS", "ILPS", "IIS", "LIS", "LPS", "LSM", "STTS", "STHS", "TSC1", "VL", "VNF"],
    "TDK InvenSense": ["ICM", "ICP", "IIM", "MPU"],
    "TE Connectivity": ["HTU", "MS5", "MS8", "SM84", "SM93", "TSYS", "TSD"],
    "Texas Instruments": ["ADC1", "ADS", "AMC", "BQ", "DAC", "DRV", "FDC", "HDC", "INA", "LDC", "LM", "LMP", "OPT", "PTMP", "TMAG", "TMP"],
    "3PEAK": ["TPAFE"],
    "Toshiba": ["TLP", "TPD"],
    "Vishay": ["VCNL", "VEML"],
    "Würth Elektronik": ["WSEN"],
}
FAMILY = sorted(((prefix, maker) for maker, prefixes in MAKERS.items() for prefix in prefixes), key=lambda p: -len(p[0]))
# Ce qui accompagne la puce sur la carte : alimentation, niveaux, amplificateurs.
HELPERS = re.compile(r"PCA9306|BH\d\dPB|MCP60\d|MCP15[04]1|LM4864|ADP195|TXB|NC7")
# Des puces sans bus : une autre, que TME ne nomme pas toujours, répond à l'adresse de la carte. Mieux vaut ne rien
# proposer que d'associer cette adresse à la mauvaise puce.
NO_BUS = re.compile(r"ACS(37|7)|MLX91210|MPXV|LMP91|GUVC|TP4056|LTC69|MiCS|KMZ")
# Un capteur analogique passe par un convertisseur : c'est lui, et pas le capteur, qui répond sur le bus.
ON_THE_BUS = re.compile(r"MCP3\d\d\d|ADS1\d\d\d")
# Deux fautes de frappe du catalogue.
TYPOS = {"ADPS9930": "APDS-9930", "AET-9922": "AEAT-9922"}
NOT_CHIPS = ("Click board", "prototype board")
CHIP = re.compile(r"^(?=.*(\d|WSEN))[A-Za-z0-9][\w.-]{3,}$")
VOLTS = re.compile(r"VDC$")
BUS_PINS = "pins"
RAILS = {"3.3VDC": "3v3", "5VDC": "5v"}


def maker_of(chip):
    return next((maker for prefix, maker in FAMILY if chip.startswith(prefix)), "")


def guess(description):
    """La puce, son fabricant et le rail s'il est dit ; None sans une puce sûre et son fabricant."""
    parts = [p.strip() for p in description.split(";") if p.strip() not in NOT_CHIPS]
    chips = [re.split(r"[ /]", c.strip())[0] for p in parts if not VOLTS.search(p) for c in p.split(",")]
    chips = [TYPOS.get(c, c) for c in chips if CHIP.match(c) and not HELPERS.match(c) and not NO_BUS.match(c)]
    chips.sort(key=lambda c: not ON_THE_BUS.match(c))
    if not chips or not maker_of(chips[0]):
        return None
    # Les deux tensions, ou aucune : TME ne tranche pas, donc nous non plus.
    rail = RAILS.get(next((p for p in parts if VOLTS.search(p)), ""))
    return {"maker": maker_of(chips[0]), "chip": chips[0], **({"rail": rail} if rail else {})}


def descriptions(symbols):
    basic = base64.b64encode(("%s:%s" % (os.environ["TME_TOKEN"], os.environ["TME_SECRET"])).encode()).decode()
    ask = urllib.request.Request(API + "/auth/token", data=b"grant_type=client_credentials", headers={"Authorization": "Basic " + basic})
    token = json.load(urllib.request.urlopen(ask, timeout=30))["access_token"]
    found = {}
    for i in range(0, len(symbols), BATCH):
        query = urllib.parse.urlencode({"symbols[]": symbols[i:i + BATCH], "country": "FR", "language": "EN"}, doseq=True)
        ask = urllib.request.Request("%s/products?%s" % (API, query), headers={"Authorization": "Bearer " + token})
        found.update((e["symbol"], e["description"]) for e in json.load(urllib.request.urlopen(ask, timeout=40))["data"]["elements"])
        time.sleep(PAUSE_S)
    return found


def main(argv):
    symbols = [d["mpn"] for d in json.loads(DRIVERS.read_text(encoding="utf-8"))["drivers"]]
    # Un relais sans bus se nomme par son composant. Sur l'I2C, c'est un circuit que TME ne nomme pas qui répond.
    symbols += [mpn for mpn, r in json.loads(RELAYS.read_text(encoding="utf-8"))["relays"].items() if r["bus"] == BUS_PINS]
    found = {mpn: guess(text) for mpn, text in sorted(descriptions(symbols).items())}
    chips = {mpn: g for mpn, g in found.items() if g}
    rows = ",\n".join("  %s: %s" % (json.dumps(mpn), json.dumps(g, ensure_ascii=False)) for mpn, g in chips.items())
    (Path(argv[0]) if argv else OUT).write_text("{\n%s\n}\n" % rows, encoding="utf-8")
    print("%d cartes, %d puces proposées, dont %d avec leur tension" % (len(symbols), len(chips), sum("rail" in g for g in chips.values())))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
