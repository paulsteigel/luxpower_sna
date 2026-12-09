import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_URL, CONF_TIMEOUT

CODEOWNERS = []
DEPENDENCIES = ["network"]

CONF_INTERVAL = "interval"
CONF_FIRST_DELAY = "first_delay"

ddns_async_ns = cg.esphome_ns.namespace("ddns_async")
DdnsAsync = ddns_async_ns.class_("DdnsAsync", cg.Component)


def _validate_url(value):
    value = cv.string_strict(value)
    if not value.startswith("http://"):
        raise cv.Invalid("ddns_async only supports plain http:// URLs")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(DdnsAsync),
        cv.Required(CONF_URL): _validate_url,
        cv.Optional(CONF_INTERVAL, default="10min"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_TIMEOUT, default="8s"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_FIRST_DELAY, default="60s"): cv.positive_time_period_milliseconds,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_url(config[CONF_URL]))
    cg.add(var.set_interval_ms(config[CONF_INTERVAL]))
    cg.add(var.set_timeout_ms(config[CONF_TIMEOUT]))
    cg.add(var.set_first_delay_ms(config[CONF_FIRST_DELAY]))
