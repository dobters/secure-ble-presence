import math

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import CONF_FROM, CONF_TIMEOUT, CONF_TO, CONF_TYPE, CONF_UPDATE_INTERVAL

from ..secure_ble_presence import YamlConfig
from . import DOMAIN, Receiver, secure_ble_presence_ns

DEPENDENCIES = [DOMAIN]

CONF_RECEIVER_ID = "receiver_id"
CONF_ALPHA = "alpha"
CONF_RSSI_AT_1M = "rssi_at_1m"
CONF_PATH_LOSS_EXPONENT = "path_loss_exponent"
CONF_CALIBRATION = "calibration"
CONF_DATAPOINTS = "datapoints"

RssiSensor = secure_ble_presence_ns.class_("RssiSensor", sensor.Sensor)
DistanceSensor = secure_ble_presence_ns.class_("DistanceSensor", RssiSensor)


def measurement_schema(
    class_: cg.MockObjClass, unit: str, device_class: str, decimals: int
) -> cv.Schema:
    return sensor.sensor_schema(
        class_,
        unit_of_measurement=unit,
        accuracy_decimals=decimals,
        device_class=device_class,
        state_class="measurement",
    ).extend(
        {
            cv.Required(CONF_RECEIVER_ID): cv.use_id(Receiver),
            cv.Optional(CONF_UPDATE_INTERVAL, default="1s"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_TIMEOUT, default="5s"): cv.positive_time_period_milliseconds,
        }
    )


def validate_finite(value: float) -> float:
    if not math.isfinite(value):
        raise cv.Invalid("Value must be finite")
    return value


def validate_calibration[Point: dict[str, float]](datapoints: list[Point]) -> list[Point]:
    points = sorted(datapoints, key=lambda point: point[CONF_FROM])
    for point in points:
        rssi, distance = point[CONF_FROM], point[CONF_TO]
        if not math.isfinite(rssi) or rssi > 0 or not math.isfinite(distance) or distance <= 0:
            raise cv.Invalid(
                "Calibration points require finite RSSI <= 0 dBm and a finite distance > 0 m"
            )
    for left, right in zip(points, points[1:], strict=False):
        if left[CONF_FROM] == right[CONF_FROM]:
            raise cv.Invalid("Calibration RSSI values must be unique")
        if left[CONF_TO] <= right[CONF_TO]:
            raise cv.Invalid("Calibration distances must decrease as RSSI increases")
    return points


ALPHA_SCHEMA = {
    cv.Optional(CONF_ALPHA, default=0.3): cv.All(
        cv.float_, validate_finite, cv.Range(min=0, min_included=False, max=1)
    )
}

DISTANCE_SCHEMA = (
    measurement_schema(DistanceSensor, "m", "distance", 1)
    .extend(ALPHA_SCHEMA)
    .extend(
        {
            cv.Optional(CONF_RSSI_AT_1M, default="-65dBm"): cv.All(
                cv.decibel, validate_finite, cv.Range(max=0)
            ),
            cv.Optional(CONF_PATH_LOSS_EXPONENT, default=2.0): cv.All(
                cv.float_, validate_finite, cv.Range(min=0, min_included=False)
            ),
            cv.Optional(CONF_CALIBRATION, default={}): cv.Schema(
                {
                    cv.Optional(CONF_DATAPOINTS, default=[]): cv.All(
                        cv.ensure_list(sensor.validate_datapoint), validate_calibration
                    )
                }
            ),
        }
    )
)


def validate_timing[Config: YamlConfig](config: Config) -> Config:
    interval = config[CONF_UPDATE_INTERVAL].total_milliseconds
    timeout = config[CONF_TIMEOUT].total_milliseconds
    if interval < 50:
        raise cv.Invalid("update_interval must be at least 50ms", [CONF_UPDATE_INTERVAL])
    if timeout <= interval or timeout > 0xFFFFFFFF:
        raise cv.Invalid(
            "timeout must exceed update_interval and fit in 32-bit milliseconds", [CONF_TIMEOUT]
        )
    return config


CONFIG_SCHEMA = cv.All(
    cv.typed_schema(
        {
            "rssi": measurement_schema(RssiSensor, "dBm", "signal_strength", 0),
            "rssi_smoothed": measurement_schema(RssiSensor, "dBm", "signal_strength", 1).extend(
                ALPHA_SCHEMA
            ),
            "distance": DISTANCE_SCHEMA,
        },
        key=CONF_TYPE,
        lower=True,
    ),
    validate_timing,
)


async def to_code(config: YamlConfig) -> None:
    cg.add_define("USE_SECURE_BLE_RSSI")
    receiver = await cg.get_variable(config[CONF_RECEIVER_ID])
    entity = await sensor.new_sensor(config)
    cg.add(
        entity.configure(
            config[CONF_UPDATE_INTERVAL], config[CONF_TIMEOUT], config.get(CONF_ALPHA, 1.0)
        )
    )
    if config[CONF_TYPE] == "distance":
        cg.add(entity.configure_distance(config[CONF_RSSI_AT_1M], config[CONF_PATH_LOSS_EXPONENT]))
        for point in config[CONF_CALIBRATION][CONF_DATAPOINTS]:
            cg.add(entity.add_calibration_point(point[CONF_FROM], point[CONF_TO]))
    cg.add(receiver.add_rssi_sensor(entity))
