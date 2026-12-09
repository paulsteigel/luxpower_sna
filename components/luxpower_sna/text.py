"""Time-window entities for LuxPower SNA (WRITE-CAPABLE), typed as "HH:MM".

Each entity is a validated text field (24 h "HH:MM", same style as the roof-garden
schedule times) bound to ONE hold register that holds HH:MM (low byte = hour, high byte =
minute). Typing a new value writes the whole register to the inverter, after the register
has been read from the inverter once; the value shown always comes back from the inverter,
so what you see is what is stored there. Start/end of window N are consecutive registers:

    AC charge        68/69  70/71  72/73
    Forced charge    76/77  78/79  80/81
    Forced discharge 84/85  86/87  88/89
    AC first        152/153 154/155 156/157

Usage:
  text:
    - platform: luxpower_sna
      luxpower_sna_id: lux_hub
      name: "lux_${name} AC Charge Start 1"
      register: 68
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text
from esphome.const import CONF_ID

from . import luxpower_sna_ns, LUXPOWER_SNA_COMPONENT_SCHEMA, CONF_LUXPOWER_SNA_ID

CONF_REGISTER = "register"
PATTERN = "^([01][0-9]|2[0-3]):[0-5][0-9]$"

LuxpowerSNATime = luxpower_sna_ns.class_("LuxpowerSNATime", text.Text, cg.Component)

CONFIG_SCHEMA = (
    text.text_schema(LuxpowerSNATime, icon="mdi:clock-outline", mode="TEXT")
    .extend(LUXPOWER_SNA_COMPONENT_SCHEMA)
    .extend({cv.Required(CONF_REGISTER): cv.int_range(min=0, max=239)})
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_LUXPOWER_SNA_ID])
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await text.register_text(var, config, min_length=5, max_length=5, pattern=PATTERN)
    cg.add(var.set_parent(hub))
    cg.add(var.set_register(config[CONF_REGISTER]))
    cg.add(hub.register_time(var))
