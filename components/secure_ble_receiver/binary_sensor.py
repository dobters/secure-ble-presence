import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import CONF_TYPE

from ..secure_ble_presence import YamlConfig
from . import DOMAIN, Receiver

DEPENDENCIES = [DOMAIN]

CONF_RECEIVER_ID = "receiver_id"
TYPE_PRESENCE = "presence"
TYPE_AUTHENTICATED = "authenticated"

CONFIG_SCHEMA = binary_sensor.binary_sensor_schema().extend(
    {
        cv.Required(CONF_RECEIVER_ID): cv.use_id(Receiver),
        cv.Required(CONF_TYPE): cv.one_of(TYPE_PRESENCE, TYPE_AUTHENTICATED, lower=True),
    }
)


async def to_code(config: YamlConfig) -> None:
    receiver = await cg.get_variable(config[CONF_RECEIVER_ID])
    sensor = await binary_sensor.new_binary_sensor(config)
    if config[CONF_TYPE] == TYPE_PRESENCE:
        cg.add(receiver.add_presence_sensor(sensor))
    else:
        cg.add(receiver.add_authenticated_sensor(sensor))
