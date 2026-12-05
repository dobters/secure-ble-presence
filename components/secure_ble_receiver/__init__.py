from typing import cast

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import esp32_ble_tracker
from esphome.components.ble_client import (
    BLE_CLIENT_SCHEMA,
    CONF_BLE_CLIENT_ID,
    BLEClientNode,
    register_ble_node,
)
from esphome.const import CONF_ID

from ..secure_ble_presence import (
    COMMON_SCHEMA,
    YamlConfig,
    encode_key,
    secure_ble_presence_ns,
    validate_esphome_version,
)

AUTO_LOAD = ["secure_ble_presence"]
DEPENDENCIES = ["esp32", "ble_client", "esp32_ble_tracker"]
DOMAIN = "secure_ble_receiver"
MULTI_CONF = True

CONF_PRESENCE_TIMEOUT = "presence_timeout"
CONF_AUTHENTICATION_INTERVAL = "authentication_interval"
CONF_AUTHENTICATION_TIMEOUT = "authentication_timeout"

Receiver = secure_ble_presence_ns.class_(
    "Receiver", cg.Component, BLEClientNode, esp32_ble_tracker.ESPBTDeviceListener
)


def validate_presence_timeout[Config: YamlConfig](config: Config) -> Config:
    presence = config[CONF_PRESENCE_TIMEOUT].total_milliseconds
    interval = config[CONF_AUTHENTICATION_INTERVAL].total_milliseconds
    timeout = config[CONF_AUTHENTICATION_TIMEOUT].total_milliseconds
    if min(interval, timeout) <= 0:
        raise cv.Invalid("authentication intervals must be greater than zero")
    if presence <= max(interval, timeout):
        raise cv.Invalid(
            "presence_timeout must exceed authentication_interval and authentication_timeout"
        )
    return config


CONFIG_SCHEMA = cv.All(
    validate_esphome_version,
    COMMON_SCHEMA.extend(cv.COMPONENT_SCHEMA)
    .extend(BLE_CLIENT_SCHEMA)
    .extend(esp32_ble_tracker.ESP_BLE_DEVICE_SCHEMA)
    .extend(
        {
            cv.GenerateID(): cv.declare_id(Receiver),
            cv.Optional(
                CONF_AUTHENTICATION_INTERVAL, default="5s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(
                CONF_AUTHENTICATION_TIMEOUT, default="2s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_PRESENCE_TIMEOUT, default="15s"): cv.positive_time_period_milliseconds,
        }
    ),
    validate_presence_timeout,
)


def FINAL_VALIDATE_SCHEMA[Config: YamlConfig](config: Config) -> Config:
    client_id = config[CONF_BLE_CLIENT_ID].id
    # ESPHome's full configuration is also a mapping at runtime.
    complete = cast(YamlConfig, fv.full_config.get())
    matches = sum(receiver[CONF_BLE_CLIENT_ID].id == client_id for receiver in complete[DOMAIN])
    if matches > 1:
        raise cv.Invalid(
            "Each secure_ble_receiver must use a separate BLE client", [CONF_BLE_CLIENT_ID]
        )
    return config


async def to_code(config: YamlConfig) -> None:
    receiver = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(receiver, config)
    await register_ble_node(receiver, config)
    await esp32_ble_tracker.register_ble_device(receiver, config)
    cg.add(
        receiver.configure(
            encode_key(config),
            config[CONF_AUTHENTICATION_INTERVAL],
            config[CONF_AUTHENTICATION_TIMEOUT],
            config[CONF_PRESENCE_TIMEOUT],
        )
    )
