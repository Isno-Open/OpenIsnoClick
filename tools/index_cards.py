#!/usr/bin/env python3
"""Toutes les cartes Click de MikroE, avec leur sorte : ce que l'application propose en plus des capteurs de drivers.json.

    python3 tools/index_cards.py <copie de mikrosdk_click_v2> [<sortie.json>]

Le nom, la référence et la liaison viennent du README de MikroE. La sorte est déduite du nom, puis des fonctions du pilote :
c'est un classement pour chercher, il peut se tromper, et rien d'autre n'en dépend.
"""
import enum
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT, DRIVERS = ROOT / "app" / "cards.json", ROOT / "app" / "drivers.json"


class Sort(enum.IntEnum):
    """Même ordre que SORTS (app/src/lib/cards.ts)."""
    MEASURE, SCREEN, LIGHT, RELAY, MOTOR, BUTTON, VOLTAGE, SOUND, RADIO, TECHNICAL = range(10)


# La première règle qui convient gagne.
BY_NAME = [
    (Sort.BUTTON, r"opto ?encoder"),
    (Sort.TECHNICAL, r"usb-?c sink|efuse|led ?power"),
    (Sort.MEASURE, r"qi ?receiver|vibra ?sense|ir ?reflect|presence|illuminance|thermostat"),
    (Sort.SCREEN, r"oled|\beink|\bdisplay|\blcd\b|\bseg\b|seg\b|matrix|bargraph|bar ?graph|alphanum|\bips\b|\btft|\bminioled|7x10|8x8|16x9|16x12|10x10|\bdot\b.*(display|matrix)|\blcd|ut-[lsm]|nixie|flicker"),
    (Sort.RADIO, r"gnss|gps|\bgsm|gsm|\blte|lte\b|\biot\b|iot\b|\b[345]g\b|nb iot|\blr\b|lr ?\d|lora|\bble\b|\bbt\b|bluetooth|wi-?fi|\brf\b|rf\b|ism\b|\bnfc|rfid|irda|xbee|enocean|thread|zigbee|z-?wave|uwb|expresslink|\brn\d|nina|anynet|neomesh|mesh|micrf|\bcc1|\bnrf|sigfox|telit|smartmesh|transceiver|tx\b.*hz|rx\b|receiver|\bdect|satellite|iridium|swarm|hz\b.*(tx|rx)|a7105|remote ?control|ir ?(transmit|remote)|m-bus rf|wireless|pulse radar iot|\bcat ?m|tag ?reader|obdii?"),
    (Sort.MOTOR, r"motor|stepper|brushless|\bservo|h-?bridge|\bfan\b|stspin|\bvibr|haptic|\bstep ?\d|multi ?stepper|piezo ?driver|\bdc ?mot|bridge driver|\bactuator|\bpump"),
    (Sort.RELAY, r"relay|solid ?switch|profet|solenoid|\bssr\b|triac|power ?switch|load ?switch|high ?side|low ?side|\bipd\b|smart ?switch|\bspdt|\bopto\b|optocoupler|darlington|efuse|hot ?swap|\bswio|valve|sink|\bheater"),
    (Sort.LIGHT, r"\bleds?\b|led\b|rgb|\bflash ?light|laser(?! ?rang)|\blamp|lighting|\bdali"),
    (Sort.BUTTON, r"button|\bkey|keypad|touch|joystick|encoder|\brotary|slider|gesture|cap ?(sense|touch|extend)|\bcap\b|proxfusion|thumbstick|trackball|\bswitch\b|gamepad|barcode|fingerprint|\bpir\b|motion(?! ?tracking)|\btilt|\bshake|alarm|capsense|dip ?switch|speech|voice|dtmf"),
    (Sort.SOUND, r"\d ?w amp|audio|\bmic\b|microphone|buzz|\bmp3|\bfm\b|headphone|speaker|\bamp ?\d|\bequalizer|codec|\bsound|\bvolume|\bnoise|play\b|\bdj\b|siren|\bvs10"),
    (Sort.MEASURE, r"temp|therm|hum\b|humid|press|baro|altitude|ambient|light|lux|\buv|colou?r|spectr|proximity|rang(er|ing|e)|distance|ultrasonic|lidar|radar|microwave|accel|gyro|imu|dof|compass|magnet|hall|angle|inclino|current|voltage|power ?(meter|monitor)|energy|meter\b|monitor|\bmon\b|batt ?mon|watt|\bph\b|ezo|\bec\b|gas|air|co2|co\b|ozone|smoke|dust|particul|voc|alcohol|methane|hydrogen|\bno2|\bo2\b|oxygen|environment|weather|\bheart|ecg|pulse|oximeter|spo2|\bhr\b|biosig|emg|eeg|gsr|force|load ?cell|weight|strain|pressure|flow|water|moisture|soil|level|liquid|vibration|geiger|radiation|\badc|adac|\brtd|thermo|sht|htu|bme|hdc|\bir ?sense|ir ?grid|irgrid|thermal|vav|turbidity|sense\b|sensor|\bldc|induct|capacit|resist(ance|ive)|reed|speed|velocity|tach|frequency|counter|r meter|\bpac\b|\bshunt|fluxgate|\bmr\b|stretch|bend|flex|grid|qvar|wind|lightning|thunder|static|seismic|earthquake|coulomb|ntc|ptc|\b\d*-?20 ?ma r|4-20ma r|\bo₂|formaldehyde|hcho|nh3|h2s|so2|ammonia|sulf|chlorine|combustible|\brms\b|zero-?cross|analog ?key|detect|vcnl|\bdiff"),
    (Sort.VOLTAGE, r"\bdac|digi ?pot|\bpot\b|gain ?amp|waveform|\bgen\b|generator|\bbuck|boost|\bldo|regulator|step ?(down|up)|\bvreg|attenuator|\bpwm|\b\d*-?20 ?ma t|4-20ma t|i sink|\bvolt|dc-?dc|\binv\b|programmable ?gain|\bfilter|\bbass|smps|pwr|\bcharge ?pump"),
    (Sort.TECHNICAL, r"eeprom|flash|fram|sram|mram|eeram|\bram\b|memory|microsd|\bsd\b|rtc|clock|\bclk|timer|\brs-?(232|485|422)|\brs ?\d|can\b|\blin\b|\buart|\busb|\bspi|\bi2c|isolat|\biso\b|\bmux|expand|\bexp|shifter|level ?shift|crypto|secure|trust|\bata\b|security|authent|\beth|ethernet|\bw5|\bplc|\bhart|io-?link|\bprofi|charger|\bupc|\bups\b|balancer|battery|\bbatt|\bfpga|\bmcu|bridge|\bhub|repeater|buffer|driver|\bxport|carrier|adapter|breakout|proto|shuttle|\bpower\b|poe|\bwatchdog|supervisor|\bbus\b|1-?wire|\bvcp|\bmcp\d|port|terminal|\bconnect|comparator|opamp|op ?amp|\bamp|logic|latch|delay|\bcounter"),
]
BY_CALL = [
    (Sort.RADIO, r"parse_gga|parse_gngga|set_sim_apn|send_sms|get_rssi"),
    (Sort.MOTOR, r"drive_motor|set_step_mode|set_direction|switch_direction"),
    (Sort.SCREEN, r"draw_|write_string|display_"),
    (Sort.MEASURE, r"^(get|read)_(temp|press|hum|current|volt|dist|accel|axis|axes|conc|lux|angle|weight|gas)"),
    (Sort.SOUND, r"set_volume|play_"),
    (Sort.VOLTAGE, r"set_vout|set_resistance|set_gain|set_output_volt|set_wiper"),
    (Sort.BUTTON, r"get_(button|key|touch)|check_(touch|key)|motion"),
    (Sort.LIGHT, r"set_(rgb|brightness|led_cur)|led_"),
    (Sort.TECHNICAL, r"memory_(read|write)|read_eeprom|write_eeprom|set_time|set_date"),
    (Sort.MOTOR, r"pwm_start"),
    (Sort.MEASURE, r"read_an_pin_v|read_voltage|read_raw_adc|get_data|read_data"),
]
# Ce que MikroE écrit dans « Type », dans l'ordre où on le cherche.
BUSES = [("I2C", "i2c"), ("SPI", "spi"), ("GPIO", "gpio"), ("UART", "uart"), ("ADC", "adc"), ("PWM", "pwm"), ("WIRE", "1w")]
DEFAULT_BUS = "gpio"


def sort_of(name, calls):
    short = re.sub(r"\s*Click.*$", "", name, flags=re.I)
    spaced = re.sub(r"([a-z])([A-Z])", r"\1 \2", short)
    for sort, pattern in BY_NAME:
        if re.search(pattern, short, re.I) or re.search(pattern, spaced, re.I):
            return sort
    return next((sort for sort, pattern in BY_CALL if any(re.search(pattern, c) for c in calls)), Sort.TECHNICAL)


def read(folder, sensors):
    readme = folder / "README.md"
    if not readme.exists():
        return None
    text = readme.read_text(encoding="utf-8", errors="replace")
    title, mpn, kind = re.search(r"^# (.+)$", text, re.M), re.search(r"MIKROE-\d+", text), re.search(r"\*\*Type\*\*\s*:\s*(.*)", text)
    if not mpn:
        return None
    headers = "\n".join(h.read_text(encoding="utf-8", errors="replace") for h in sorted(folder.glob("lib_*/include/*.h")))
    calls = [re.sub(r"^c?" + re.escape(folder.name.lstrip("c")) + "_", "", c) for c in re.findall(r"^\s*\w+\s+(\w+)\s*\(", headers, re.M)]
    name, kind = title.group(1).strip() if title else folder.name, kind.group(1).upper() if kind else ""
    sort = Sort.MEASURE if mpn.group(0) in sensors else sort_of(name, calls)
    return [folder.name, name, mpn.group(0), next((bus for word, bus in BUSES if word in kind), DEFAULT_BUS), int(sort)]


def main(argv):
    if len(argv) not in (1, 2):
        print(__doc__, file=sys.stderr)
        return 2
    source = Path(argv[0]).resolve()
    commit = subprocess.run(["git", "-C", str(source), "rev-parse", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    sensors = {d["mpn"] for d in json.loads(DRIVERS.read_text(encoding="utf-8"))["drivers"]}
    cards = [c for c in (read(f, sensors) for f in sorted((source / "clicks").iterdir())) if c]
    rows = ",\n".join("  " + json.dumps(c, ensure_ascii=False, separators=(",", ":")) for c in cards)
    (Path(argv[1]) if len(argv) == 2 else OUT).write_text('{\n "commit": "%s",\n "cards": [\n%s\n ]\n}\n' % (commit, rows), encoding="utf-8")
    print("%d cartes" % len(cards))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
