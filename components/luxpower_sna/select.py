"""Select platform for LuxPower SNA: multi-bit fields of HOLD registers (WRITE-CAPABLE).

Option index == field value. Bit layout confirmed in the LuxCloud app 5.0.1
(LocalOffGridSetFragment, SNA family). Read-modify-write: only the masked bits
change, and nothing is written until the register has been read from the inverter.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import select
from esphome.const import CONF_ID

from . import luxpower_sna_ns, CONF_LUXPOWER_SNA_ID
from . import battery_codes as bc

LuxpowerSNAComponent = luxpower_sna_ns.class_("LuxpowerSNAComponent", cg.Component)
LuxpowerSNASelect = luxpower_sna_ns.class_("LuxpowerSNASelect", select.Select, cg.Component)

# key: (register, mask, shift, options, icon[, values[, require_mask, require_value]])
# values: option index -> field value (sparse codes); require: write only while (reg & mask) == value
SELECTS = {
    "work_mode":              (110, 0x0800, 11, ["Self Consumption", "Charge First"], "mdi:cog-transfer"),
    "ac_charge_type":         (120, 0x000E, 1,  ["Disable", "Time", "Battery Voltage", "Battery SOC",
                                                 "Battery Voltage and Time", "Battery SOC and Time"], "mdi:transmission-tower-import"),
    "discharge_control_type": (120, 0x0030, 4,  ["Voltage", "SOC"], "mdi:battery-arrow-down"),
    "on_grid_eod_type":       (120, 0x0040, 6,  ["Voltage", "SOC"], "mdi:battery-arrow-down-outline"),
    "pv_input_mode":          (20,  0xFFFF, 0,  ["No PV Panel", "PV1 Only", "PV2 Only",
                                                 "PV1, PV2 Same Panel String", "PV1, PV2 Different Panel String"], "mdi:solar-panel"),
    # Reg 0 (HOLD_MODEL) also holds power rating / meter bits: RMW of the masked field only.
    "battery_type":           (bc.BAT_TYPE_REG, bc.BAT_TYPE_MASK, bc.BAT_TYPE_SHIFT, bc.BAT_TYPE_OPTIONS, "mdi:battery-unknown"),
    "lithium_battery_brand":  (bc.BAT_TYPE_REG, bc.BAT_FIELD_MASK, bc.BAT_FIELD_SHIFT, bc.LITHIUM_OPTIONS, "mdi:battery-check",
                               bc.LITHIUM_VALUES, bc.BAT_TYPE_MASK, bc.BAT_TYPE_LITHIUM),
    "lead_acid_capacity":     (bc.BAT_TYPE_REG, bc.BAT_FIELD_MASK, bc.BAT_FIELD_SHIFT, bc.LEAD_ACID_OPTIONS, "mdi:car-battery",
                               None, bc.BAT_TYPE_MASK, bc.BAT_TYPE_LEAD_ACID),
}

CONFIG_SCHEMA = cv.Schema({
    cv.GenerateID(CONF_LUXPOWER_SNA_ID): cv.use_id(LuxpowerSNAComponent),
    **{
        cv.Optional(k): select.select_schema(LuxpowerSNASelect, icon=v[4]).extend(cv.COMPONENT_SCHEMA)
        for k, v in SELECTS.items()
    },
})


async def to_code(config):
    hub = await cg.get_variable(config[CONF_LUXPOWER_SNA_ID])
    for key, (register, mask, shift, options, _icon, *extra) in SELECTS.items():
        if key not in config:
            continue
        values = extra[0] if len(extra) > 0 else None
        req_mask, req_value = (extra[1], extra[2]) if len(extra) > 2 else (0, 0)
        conf = config[key]
        var = cg.new_Pvariable(conf[CONF_ID])
        await cg.register_component(var, conf)
        await select.register_select(var, conf, options=options)
        cg.add(var.set_parent(hub))
        cg.add(var.set_register(register))
        cg.add(var.set_bitmask(mask))
        cg.add(var.set_bitshift(shift))
        if values is not None:
            cg.add(var.set_values(values))
        if req_mask:
            cg.add(var.set_require(req_mask, req_value))
        cg.add(hub.register_select(var))
