import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.esp32_ble_server import BLEServer
from esphome.const import CONF_ID

from ..secure_ble_presence import (
    COMMON_SCHEMA,
    YamlConfig,
    encode_key,
    secure_ble_presence_ns,
    validate_esphome_version,
)

AUTO_LOAD = ["esp32_ble_server", "secure_ble_presence"]
DEPENDENCIES = ["esp32"]
DOMAIN = "secure_ble_beacon"

CONF_BLE_SERVER_ID = "ble_server_id"

Beacon = secure_ble_presence_ns.class_("Beacon", cg.Component)

BEACON_SCHEMA = COMMON_SCHEMA.extend(cv.COMPONENT_SCHEMA).extend(
    {
        cv.GenerateID(): cv.declare_id(Beacon),
        cv.GenerateID(CONF_BLE_SERVER_ID): cv.use_id(BLEServer),
    }
)

CONFIG_SCHEMA = cv.All(validate_esphome_version, BEACON_SCHEMA)


async def to_code(config: YamlConfig) -> None:
    server = await cg.get_variable(config[CONF_BLE_SERVER_ID])
    beacon = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(beacon, config)
    cg.add(beacon.configure(server, encode_key(config)))
