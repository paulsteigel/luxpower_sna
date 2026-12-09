"""Read-only binary sensors for LuxPower SNA: single flag bits of HOLD registers.

Bit positions confirmed in the LuxCloud app (LocalOffGridSetFragment, SNA family):
  reg 110: PV_GRID_OFF_EN b0, RUN_WITHOUT_GRID b1, MICRO_GRID_EN b2, BAT_SHARED b3,
           BUZZER_EN b7, TAKE_LOAD_TOGETHER b10, GREEN_EN b14
  reg 21 : EPS_EN b0, AC_CHARGE b7, SET_TO_STANDBY b9, FORCED_DISCHG b10,
           FORCED_CHG b11, FEED_IN_GRID b15
(reg 110 b4 CHARGE_LAST is not in the SNA table of the app; it comes from the
existing switch definition of this repo.)
No write path: use the switch platform to change a flag.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor

from . import LUXPOWER_SNA_COMPONENT_SCHEMA, CONF_LUXPOWER_SNA_ID

# key: (register, mask, icon)
FLAGS = {
    "flag_pv_grid_off":        (110, 1 << 0,  "mdi:solar-power"),
    "flag_run_without_grid":   (110, 1 << 1,  "mdi:transmission-tower-off"),
    "flag_micro_grid":         (110, 1 << 2,  "mdi:home-lightning-bolt-outline"),
    "flag_battery_shared":     (110, 1 << 3,  "mdi:battery-sync"),
    "flag_charge_last":        (110, 1 << 4,  "mdi:battery-clock"),
    "flag_buzzer":             (110, 1 << 7,  "mdi:bell"),
    "flag_take_load_together": (110, 1 << 10, "mdi:home-switch"),
    "flag_green_mode":         (110, 1 << 14, "mdi:leaf"),
    "flag_eps_enable":         (21,  1 << 0,  "mdi:home-battery"),
    "flag_ac_charge":          (21,  1 << 7,  "mdi:battery-charging"),
    "flag_standby":            (21,  1 << 9,  "mdi:power-sleep"),
    "flag_forced_discharge":   (21,  1 << 10, "mdi:battery-arrow-down"),
    "flag_forced_charge":      (21,  1 << 11, "mdi:battery-arrow-up"),
    "flag_feed_in_grid":       (21,  1 << 15, "mdi:transmission-tower-export"),
}

CONFIG_SCHEMA = cv.All(
    LUXPOWER_SNA_COMPONENT_SCHEMA.extend({
        cv.Optional(k): binary_sensor.binary_sensor_schema(icon=v[2]) for k, v in FLAGS.items()
    }),
    cv.has_at_least_one_key(*FLAGS.keys()),
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_LUXPOWER_SNA_ID])
    for key, (reg, mask, _icon) in FLAGS.items():
        if key not in config:
            continue
        var = await binary_sensor.new_binary_sensor(config[key])
        cg.add(hub.add_hold_flag(var, reg, mask))
