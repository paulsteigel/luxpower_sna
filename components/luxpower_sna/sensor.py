"""ESPHome sensor platform for LuxPower SNA component."""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor, text_sensor
from esphome.const import (
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_CURRENT,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_FREQUENCY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_AMPERE,
    UNIT_CELSIUS,
    UNIT_HERTZ,
    UNIT_KILOWATT_HOURS,
    ENTITY_CATEGORY_DIAGNOSTIC,
    UNIT_PERCENT,
    UNIT_SECOND,
    UNIT_VOLT,
    UNIT_WATT,
)

from . import LUXPOWER_SNA_COMPONENT_SCHEMA, CONF_LUXPOWER_SNA_ID
from . import battery_codes as bc

# Maps YAML key → C++ setter suffix (both identical here)
YAML_TO_C = {
    # Text sensors
    "lux_status_text":          "lux_status_text",
    "lux_battery_status_text":  "lux_battery_status_text",
    "scan_status_text": "scan_status_text",
    "link_status_text": "link_status_text",
    "data_age": "data_age",
    # Bank 0 – live
    "lux_current_solar_voltage_1":   "lux_current_solar_voltage_1",
    "lux_current_solar_voltage_2":   "lux_current_solar_voltage_2",
    "lux_current_solar_voltage_3":   "lux_current_solar_voltage_3",
    "lux_battery_voltage":           "lux_battery_voltage",
    "lux_battery_percent":           "lux_battery_percent",
    "soh":                           "soh",
    "lux_internal_fault":            "lux_internal_fault",
    "lux_current_solar_output_1":    "lux_current_solar_output_1",
    "lux_current_solar_output_2":    "lux_current_solar_output_2",
    "lux_current_solar_output_3":    "lux_current_solar_output_3",
    "lux_battery_charge":            "lux_battery_charge",
    "lux_battery_discharge":         "lux_battery_discharge",
    "lux_grid_voltage_r":            "lux_grid_voltage_r",
    "lux_grid_voltage_s":            "lux_grid_voltage_s",
    "lux_grid_voltage_t":            "lux_grid_voltage_t",
    "lux_grid_frequency_live":       "lux_grid_frequency_live",
    "lux_grid_voltage_live":         "lux_grid_voltage_live",
    "lux_power_from_inverter_live":  "lux_power_from_inverter_live",
    "lux_power_to_inverter_live":    "lux_power_to_inverter_live",
    "lux_power_current_clamp":       "lux_power_current_clamp",
    "grid_power_factor":             "grid_power_factor",
    "eps_voltage_r":                 "eps_voltage_r",
    "eps_voltage_s":                 "eps_voltage_s",
    "eps_voltage_t":                 "eps_voltage_t",
    "eps_frequency":                 "eps_frequency",
    "lux_power_to_eps":              "lux_power_to_eps",
    "lux_power_to_grid_live":        "lux_power_to_grid_live",
    "lux_power_from_grid_live":      "lux_power_from_grid_live",
    "lux_daily_solar_array_1":       "lux_daily_solar_array_1",
    "lux_daily_solar_array_2":       "lux_daily_solar_array_2",
    "lux_daily_solar_array_3":       "lux_daily_solar_array_3",
    "lux_power_from_inverter_daily": "lux_power_from_inverter_daily",
    "lux_power_to_inverter_daily":   "lux_power_to_inverter_daily",
    "lux_daily_battery_charge":      "lux_daily_battery_charge",
    "lux_daily_battery_discharge":   "lux_daily_battery_discharge",
    "lux_power_to_eps_daily":        "lux_power_to_eps_daily",
    "lux_power_to_grid_daily":       "lux_power_to_grid_daily",
    "lux_power_from_grid_daily":     "lux_power_from_grid_daily",
    "bus1_voltage":                  "bus1_voltage",
    "bus2_voltage":                  "bus2_voltage",
    # Derived
    "lux_current_solar_output":      "lux_current_solar_output",
    "lux_daily_solar":               "lux_daily_solar",
    "lux_power_to_home":             "lux_power_to_home",
    "lux_battery_flow":              "lux_battery_flow",
    "lux_grid_flow":                 "lux_grid_flow",
    "lux_home_consumption_live":     "lux_home_consumption_live",
    "lux_home_consumption":          "lux_home_consumption",
    # Bank 1 – totals
    "lux_total_solar_array_1":       "lux_total_solar_array_1",
    "lux_total_solar_array_2":       "lux_total_solar_array_2",
    "lux_total_solar_array_3":       "lux_total_solar_array_3",
    "lux_power_from_inverter_total": "lux_power_from_inverter_total",
    "lux_power_to_inverter_total":   "lux_power_to_inverter_total",
    "lux_total_battery_charge":      "lux_total_battery_charge",
    "lux_total_battery_discharge":   "lux_total_battery_discharge",
    "lux_power_to_eps_total":        "lux_power_to_eps_total",
    "lux_power_to_grid_total":       "lux_power_to_grid_total",
    "lux_power_from_grid_total":     "lux_power_from_grid_total",
    "lux_fault_code":                "lux_fault_code",
    "lux_warning_code":              "lux_warning_code",
    "lux_internal_temp":             "lux_internal_temp",
    "lux_radiator1_temp":            "lux_radiator1_temp",
    "lux_radiator2_temp":            "lux_radiator2_temp",
    "lux_battery_temperature_live":  "lux_battery_temperature_live",
    "lux_uptime":                    "lux_uptime",
    "lux_total_solar":               "lux_total_solar",
    "lux_home_consumption_total":    "lux_home_consumption_total",
    # Bank 2 – BMS
    "lux_bms_limit_charge":          "lux_bms_limit_charge",
    "lux_bms_limit_discharge":       "lux_bms_limit_discharge",
    "charge_voltage_ref":            "charge_voltage_ref",
    "discharge_cutoff_voltage":      "discharge_cutoff_voltage",
    "battery_status_inv":            "battery_status_inv",
    "lux_battery_count":             "lux_battery_count",
    "lux_battery_capacity_ah":       "lux_battery_capacity_ah",
    "lux_battery_current":           "lux_battery_current",
    "max_cell_volt":                 "max_cell_volt",
    "min_cell_volt":                 "min_cell_volt",
    "max_cell_temp":                 "max_cell_temp",
    "min_cell_temp":                 "min_cell_temp",
    "lux_battery_cycle_count":       "lux_battery_cycle_count",
    "lux_home_consumption_2_live":   "lux_home_consumption_2_live",
    # Bank 3 – Generator
    "lux_current_generator_voltage":       "lux_current_generator_voltage",
    "lux_current_generator_frequency":     "lux_current_generator_frequency",
    "lux_current_generator_power":         "lux_current_generator_power",
    "lux_current_generator_power_daily":   "lux_current_generator_power_daily",
    "lux_current_generator_power_all":     "lux_current_generator_power_all",
    "lux_current_eps_L1_voltage":          "lux_current_eps_L1_voltage",
    "lux_current_eps_L2_voltage":          "lux_current_eps_L2_voltage",
    "lux_current_eps_L1_watt":             "lux_current_eps_L1_watt",
    "lux_current_eps_L2_watt":             "lux_current_eps_L2_watt",
    # Bank 4
    "p_load_ongrid":  "p_load_ongrid",
    "e_load_day":     "e_load_day",
    "e_load_all_l":   "e_load_all_l",
}

TEXT_SENSORS = {"lux_status_text", "lux_battery_status_text", "scan_status_text", "link_status_text"}

# ---------------------------------------------------------------------------
# READ-ONLY views of HOLD registers (found by reverse engineering the LuxCloud
# app 5.0.1, see docs/luxcloud-app-vs-repo.md). They only read the hold cache
# that the hub already polls, so they add NO extra traffic and have NO write path.
# ---------------------------------------------------------------------------
# key: (register, mask, shift, scale, signed, unit, device_class, decimals, icon)
HOLD_NUM = {
    "hold_pv_start_voltage":            (22,  0xFFFF, 0, 0.1, False, UNIT_VOLT,    DEVICE_CLASS_VOLTAGE, 1, "mdi:solar-power"),
    "hold_eps_voltage_set":             (90,  0xFFFF, 0, 1.0, False, UNIT_VOLT,    DEVICE_CLASS_VOLTAGE, 0, "mdi:power-plug-battery"),   # verified: raw 230
    "hold_eps_frequency_set":           (91,  0xFFFF, 0, 1.0, False, UNIT_HERTZ,   DEVICE_CLASS_FREQUENCY, 0, "mdi:sine-wave"),            # verified: raw 50
    "hold_output_configuration":        (145, 0xFFFF, 0, 1.0, False, None,         None,                 0, "mdi:cog-outline"),
    "hold_line_mode_input":             (146, 0xFFFF, 0, 1.0, False, None,         None,                 0, "mdi:cog-outline"),
    "hold_battery_capacity":            (147, 0xFFFF, 0, 1.0, False, "Ah",         None,                 0, "mdi:battery-heart-variant"),
    "hold_battery_nominal_voltage":     (148, 0xFFFF, 0, 0.1, False, UNIT_VOLT,    DEVICE_CLASS_VOLTAGE, 1, "mdi:battery"),
    "hold_floating_voltage":            (144, 0xFFFF, 0, 0.1, False, UNIT_VOLT,    DEVICE_CLASS_VOLTAGE, 1, "mdi:battery-charging-high"),  # app: HOLD_FLOATING_VOLTAGE (CipherSuite const in jadx)
    "hold_spec_load_compensate":        (137, 0xFFFF, 0, 1.0, False, UNIT_WATT,    DEVICE_CLASS_POWER,   0, "mdi:scale-balance"),          # app: HOLD_SPEC_LOAD_COMPENSATE, unit unverified
    "hold_rule":                        (0,   0x001F, 0, 1.0, False, None,         None,                 0, "mdi:earth"),                 # MODEL_BIT_RULE = reg 0 bits 0-4 (0 = EU General 50Hz)
    "hold_equalization_voltage":        (149, 0xFFFF, 0, 0.1, False, UNIT_VOLT,    DEVICE_CLASS_VOLTAGE, 1, "mdi:battery-sync"),
    "hold_equalization_period":         (150, 0xFFFF, 0, 1.0, False, "d",          None,                 0, "mdi:calendar-sync"),
    "hold_equalization_time":           (151, 0xFFFF, 0, 1.0, False, "h",          None,                 0, "mdi:timer-outline"),
    "hold_battery_low_to_utility_voltage": (166, 0xFFFF, 0, 0.1, False, UNIT_VOLT, DEVICE_CLASS_VOLTAGE, 1, "mdi:battery-alert"),
    "hold_battery_low_to_utility_soc":  (167, 0xFFFF, 0, 1.0, False, UNIT_PERCENT, None,                 0, "mdi:battery-alert"),
    "hold_max_ac_input_power":          (176, 0xFFFF, 0, 100.0, False, UNIT_WATT,    DEVICE_CLASS_POWER,   0, "mdi:transmission-tower-import"),
    "hold_max_generator_input_power":   (177, 0xFFFF, 0, 1.0, False, UNIT_WATT,    DEVICE_CLASS_POWER,   0, "mdi:engine"),
    "hold_max_gen_charge_current":      (198, 0xFFFF, 0, 1.0, False, UNIT_AMPERE,  DEVICE_CLASS_CURRENT, 0, "mdi:engine"),
    "hold_model_low":                   (0,   0xFFFF, 0, 1.0, False, None,         None,                 0, "mdi:identifier"),
    "hold_model_high":                  (1,   0xFFFF, 0, 1.0, False, None,         None,                 0, "mdi:identifier"),
}

# key: (register, mask, shift, [option text, index == field value], icon[, require_mask, require_value])
HOLD_ENUM = {
    "hold_work_mode":              (110, 0x0800, 11, ["Self Consumption", "Charge First"], "mdi:cog-transfer"),
    "hold_ac_charge_type":         (120, 0x000E, 1,  ["Disable", "Time", "Battery Voltage", "Battery SOC",
                                                      "Battery Voltage and Time", "Battery SOC and Time"], "mdi:transmission-tower-import"),
    "hold_discharge_control_type": (120, 0x0030, 4,  ["Voltage", "SOC", "SOC and Voltage"], "mdi:battery-arrow-down"),
    "hold_on_grid_eod_type":       (120, 0x0040, 6,  ["Voltage", "SOC"], "mdi:battery-arrow-down-outline"),
    "hold_pv_input_mode":          (20,  0xFFFF, 0,  ["No PV Panel", "PV1 Only", "PV2 Only",
                                                      "PV1, PV2 Same Panel String", "PV1, PV2 Different Panel String"], "mdi:solar-panel"),
    # Reg 0 (HOLD_MODEL): battery type, and the bit 10-14 field read as brand or capacity per type
    "hold_battery_type":           (bc.BAT_TYPE_REG, bc.BAT_TYPE_MASK, bc.BAT_TYPE_SHIFT, bc.BAT_TYPE_OPTIONS, "mdi:battery-unknown"),
    "hold_lithium_battery_brand":  (bc.BAT_TYPE_REG, bc.BAT_FIELD_MASK, bc.BAT_FIELD_SHIFT, bc.LITHIUM_TEXT, "mdi:battery-check",
                                    bc.BAT_TYPE_MASK, bc.BAT_TYPE_LITHIUM),
    "hold_lead_acid_capacity":     (bc.BAT_TYPE_REG, bc.BAT_FIELD_MASK, bc.BAT_FIELD_SHIFT, bc.LEAD_ACID_OPTIONS, "mdi:car-battery",
                                    bc.BAT_TYPE_MASK, bc.BAT_TYPE_LEAD_ACID),
}

# key: (register, icon)   value = low byte hour, high byte minute
HOLD_TIME = {}
for _name, _base in (("ac_charge", 68), ("forced_charge", 76), ("forced_discharge", 84), ("ac_first", 152)):
    for _slot in range(3):
        HOLD_TIME[f"hold_{_name}_start_{_slot + 1}"] = (_base + 2 * _slot,     "mdi:clock-start")
        HOLD_TIME[f"hold_{_name}_end_{_slot + 1}"]   = (_base + 2 * _slot + 1, "mdi:clock-end")

M = STATE_CLASS_MEASUREMENT
TI = STATE_CLASS_TOTAL_INCREASING

SENSOR_TYPES = {
    "lux_status_text":         text_sensor.text_sensor_schema(icon="mdi:information-outline"),
    "lux_battery_status_text": text_sensor.text_sensor_schema(icon="mdi:battery-alert"),
    "scan_status_text": text_sensor.text_sensor_schema(icon="mdi:magnify"),
    "link_status_text": text_sensor.text_sensor_schema(icon="mdi:lan-connect", entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "data_age": sensor.sensor_schema(unit_of_measurement=UNIT_SECOND, icon="mdi:timer-sand", state_class=STATE_CLASS_MEASUREMENT, accuracy_decimals=0, entity_category=ENTITY_CATEGORY_DIAGNOSTIC),

    "lux_current_solar_voltage_1": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:solar-panel"),
    "lux_current_solar_voltage_2": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:solar-panel"),
    "lux_current_solar_voltage_3": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:solar-panel"),
    "lux_battery_voltage":     sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:battery"),
    "lux_battery_percent":     sensor.sensor_schema(unit_of_measurement=UNIT_PERCENT, device_class=DEVICE_CLASS_BATTERY, state_class=M, accuracy_decimals=0),
    "soh":                     sensor.sensor_schema(unit_of_measurement=UNIT_PERCENT, icon="mdi:battery-heart", state_class=M, accuracy_decimals=0),
    "lux_internal_fault":      sensor.sensor_schema(icon="mdi:alert-circle", state_class=M, accuracy_decimals=0),

    "lux_current_solar_output_1": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:solar-power"),
    "lux_current_solar_output_2": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:solar-power"),
    "lux_current_solar_output_3": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:solar-power"),
    "lux_current_solar_output":   sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:solar-power"),

    "lux_battery_charge":    sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:battery-plus"),
    "lux_battery_discharge": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:battery-minus"),

    "lux_grid_voltage_r":     sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "lux_grid_voltage_s":     sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "lux_grid_voltage_t":     sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "lux_grid_voltage_live":  sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:transmission-tower"),
    "lux_grid_frequency_live":sensor.sensor_schema(unit_of_measurement=UNIT_HERTZ, device_class=DEVICE_CLASS_FREQUENCY, state_class=M, accuracy_decimals=2),

    "lux_power_from_inverter_live": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:transmission-tower-export"),
    "lux_power_to_inverter_live":   sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:transmission-tower-import"),
    "lux_power_current_clamp":      sensor.sensor_schema(unit_of_measurement=UNIT_AMPERE, device_class=DEVICE_CLASS_CURRENT, state_class=M, accuracy_decimals=2, icon="mdi:current-ac"),
    "grid_power_factor":            sensor.sensor_schema(icon="mdi:angle-acute", state_class=M, accuracy_decimals=3),

    "eps_voltage_r":   sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "eps_voltage_s":   sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "eps_voltage_t":   sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "eps_frequency":   sensor.sensor_schema(unit_of_measurement=UNIT_HERTZ, device_class=DEVICE_CLASS_FREQUENCY, state_class=M, accuracy_decimals=2),
    "lux_power_to_eps":sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:power-plug-off"),

    "lux_power_to_grid_live":   sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:transmission-tower-export"),
    "lux_power_from_grid_live": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:transmission-tower-import"),

    "lux_daily_solar_array_1":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_daily_solar_array_2":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_daily_solar_array_3":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_daily_solar":          sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2, icon="mdi:solar-panel"),
    "lux_power_from_inverter_daily": sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_power_to_inverter_daily":   sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_daily_battery_charge":      sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_daily_battery_discharge":   sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_power_to_eps_daily":        sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_power_to_grid_daily":       sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_power_from_grid_daily":     sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),

    "bus1_voltage": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:flash-triangle"),
    "bus2_voltage": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:flash-triangle"),

    "lux_power_to_home":         sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:home-lightning-bolt"),
    "lux_battery_flow":          sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:battery-arrow-up-down"),
    "lux_grid_flow":             sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:transmission-tower"),
    "lux_home_consumption_live": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:home-lightning-bolt"),
    "lux_home_consumption":      sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2, icon="mdi:home-lightning-bolt-outline"),

    # Bank 1
    "lux_total_solar_array_1":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_total_solar_array_2":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_total_solar_array_3":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_total_solar":          sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1, icon="mdi:solar-panel-large"),
    "lux_power_from_inverter_total": sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_power_to_inverter_total":   sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_total_battery_charge":      sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_total_battery_discharge":   sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_power_to_eps_total":        sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_power_to_grid_total":       sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_power_from_grid_total":     sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_home_consumption_total":    sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1, icon="mdi:home-lightning-bolt"),

    "lux_fault_code":   sensor.sensor_schema(icon="mdi:alert-circle", state_class=M, accuracy_decimals=0),
    "lux_warning_code": sensor.sensor_schema(icon="mdi:alert", state_class=M, accuracy_decimals=0),
    "lux_internal_temp":            sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=0),
    "lux_radiator1_temp":           sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=0),
    "lux_radiator2_temp":           sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=0),
    "lux_battery_temperature_live": sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=0),
    "lux_uptime":       sensor.sensor_schema(icon="mdi:timer", state_class=TI, accuracy_decimals=0),

    # Bank 2
    "lux_bms_limit_charge":    sensor.sensor_schema(unit_of_measurement=UNIT_AMPERE, device_class=DEVICE_CLASS_CURRENT, state_class=M, accuracy_decimals=2, icon="mdi:battery-arrow-up"),
    "lux_bms_limit_discharge": sensor.sensor_schema(unit_of_measurement=UNIT_AMPERE, device_class=DEVICE_CLASS_CURRENT, state_class=M, accuracy_decimals=2, icon="mdi:battery-arrow-down"),
    "charge_voltage_ref":      sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "discharge_cutoff_voltage":sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1),
    "battery_status_inv":      sensor.sensor_schema(icon="mdi:information", state_class=M, accuracy_decimals=0),
    "lux_battery_count":       sensor.sensor_schema(icon="mdi:numeric", state_class=M, accuracy_decimals=0),
    "lux_battery_capacity_ah": sensor.sensor_schema(unit_of_measurement="Ah", icon="mdi:battery-high", state_class=M, accuracy_decimals=0),
    "lux_battery_current":     sensor.sensor_schema(unit_of_measurement=UNIT_AMPERE, device_class=DEVICE_CLASS_CURRENT, state_class=M, accuracy_decimals=2),
    "max_cell_volt":   sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=3, icon="mdi:battery-plus"),
    "min_cell_volt":   sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=3, icon="mdi:battery-minus"),
    "max_cell_temp":   sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=1, icon="mdi:thermometer-high"),
    "min_cell_temp":   sensor.sensor_schema(unit_of_measurement=UNIT_CELSIUS, device_class=DEVICE_CLASS_TEMPERATURE, state_class=M, accuracy_decimals=1, icon="mdi:thermometer-low"),
    "lux_battery_cycle_count":    sensor.sensor_schema(icon="mdi:battery-sync", state_class=TI, accuracy_decimals=0),
    "lux_home_consumption_2_live":sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:home-lightning-bolt"),

    # Bank 3
    "lux_current_generator_voltage":     sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:engine"),
    "lux_current_generator_frequency":   sensor.sensor_schema(unit_of_measurement=UNIT_HERTZ, device_class=DEVICE_CLASS_FREQUENCY, state_class=M, accuracy_decimals=2, icon="mdi:sine-wave"),
    "lux_current_generator_power":       sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:engine"),
    "lux_current_generator_power_daily": sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "lux_current_generator_power_all":   sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
    "lux_current_eps_L1_voltage": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:power-plug-off"),
    "lux_current_eps_L2_voltage": sensor.sensor_schema(unit_of_measurement=UNIT_VOLT, device_class=DEVICE_CLASS_VOLTAGE, state_class=M, accuracy_decimals=1, icon="mdi:power-plug-off"),
    "lux_current_eps_L1_watt":    sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:power-plug-off"),
    "lux_current_eps_L2_watt":    sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:power-plug-off"),

    # Bank 4
    "p_load_ongrid": sensor.sensor_schema(unit_of_measurement=UNIT_WATT, device_class=DEVICE_CLASS_POWER, state_class=M, accuracy_decimals=0, icon="mdi:home-lightning-bolt"),
    "e_load_day":    sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=2),
    "e_load_all_l":  sensor.sensor_schema(unit_of_measurement=UNIT_KILOWATT_HOURS, device_class=DEVICE_CLASS_ENERGY, state_class=TI, accuracy_decimals=1),
}

for _k, (_r, _m, _sh, _sc, _sg, _unit, _dc, _dec, _icon) in HOLD_NUM.items():
    _kw = dict(accuracy_decimals=_dec, icon=_icon, state_class=M)
    if _unit is not None:
        _kw["unit_of_measurement"] = _unit
    if _dc is not None:
        _kw["device_class"] = _dc
    SENSOR_TYPES[_k] = sensor.sensor_schema(**_kw)
for _k, (_r, _m, _sh, _opts, _icon, *_x) in HOLD_ENUM.items():
    SENSOR_TYPES[_k] = text_sensor.text_sensor_schema(icon=_icon)
for _k, (_r, _icon) in HOLD_TIME.items():
    SENSOR_TYPES[_k] = text_sensor.text_sensor_schema(icon=_icon)

CONFIG_SCHEMA = cv.All(
    LUXPOWER_SNA_COMPONENT_SCHEMA.extend(
        {cv.Optional(k): v for k, v in SENSOR_TYPES.items()}
    ),
    cv.has_at_least_one_key(*SENSOR_TYPES.keys()),
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_LUXPOWER_SNA_ID])

    for yaml_key, c_name in YAML_TO_C.items():
        if yaml_key not in config:
            continue
        conf = config[yaml_key]
        if yaml_key in TEXT_SENSORS:
            sens = await text_sensor.new_text_sensor(conf)
        else:
            sens = await sensor.new_sensor(conf)
        cg.add(getattr(hub, f"set_{c_name}_sensor")(sens))

    # ---- read-only hold-register views ----
    for key, (reg, mask, shift, scale, signed, *_rest) in HOLD_NUM.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(hub.add_hold_sensor(sens, reg, mask, shift, scale, signed))
    for key, (reg, mask, shift, opts, _icon, *req) in HOLD_ENUM.items():
        if key in config:
            sens = await text_sensor.new_text_sensor(config[key])
            if req:
                cg.add(hub.add_hold_text(sens, reg, mask, shift, opts, req[0], req[1]))
            else:
                cg.add(hub.add_hold_text(sens, reg, mask, shift, opts))
    for key, (reg, _icon) in HOLD_TIME.items():
        if key in config:
            sens = await text_sensor.new_text_sensor(config[key])
            cg.add(hub.add_hold_time(sens, reg))
