import re
from typing import Any

import esphome.codegen as cg
import esphome.config_validation as cv

DOMAIN = "secure_ble_presence"
CONF_PSK = "psk"
validate_esphome_version = cv.require_esphome_version(2026, 11, 2)
secure_ble_presence_ns = cg.esphome_ns.namespace(DOMAIN)

# ESPHome schemas determine the value types at runtime.
type YamlConfig = dict[str, Any]


def validate_psk(value: object) -> str:
    if not isinstance(value, str) or re.fullmatch(r"[0-9a-fA-F]{64}", value) is None:
        raise cv.Invalid("psk must contain exactly 64 hexadecimal characters")
    return value


COMMON_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_PSK): cv.sensitive(validate_psk),
    }
)


def encode_key(config: YamlConfig) -> cg.ArrayInitializer:
    return cg.ArrayInitializer(*bytes.fromhex(config[CONF_PSK]))
