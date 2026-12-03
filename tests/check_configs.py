import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE_CONFIGS = ("beacon.yaml", "receiver.yaml", "multiple_beacons.yaml")


def expect_invalid(path: Path, source: str, message: str) -> None:
    path.write_text(source, encoding="utf-8")
    result = subprocess.run(
        [sys.executable, "-m", "esphome", "config", str(path)],
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode == 0 or message not in result.stdout + result.stderr:
        raise AssertionError(f"Expected {path.name} to be rejected with: {message}")


def test_firmware_configs() -> None:
    with TemporaryDirectory() as directory:
        root = Path(directory)
        fixtures = root / "tests" / "firmware"
        shutil.copytree(
            ROOT / "tests" / "firmware",
            fixtures,
            ignore=shutil.ignore_patterns("secrets.yaml", ".esphome", "build"),
        )
        (root / "components").symlink_to(ROOT / "components", target_is_directory=True)
        # Deterministic fixtures for schema validation only.
        (fixtures / "secrets.yaml").write_text(
            f'ble_presence_psk: "{"ab" * 32}"\n'
            f'beacon_a_psk: "{"cd" * 32}"\n'
            f'beacon_b_psk: "{"ef" * 32}"\n',
            encoding="utf-8",
        )
        for name in FIRMWARE_CONFIGS:
            subprocess.run(
                [
                    sys.executable,
                    "-m",
                    "esphome",
                    "compile",
                    "--only-generate",
                    str(fixtures / name),
                ],
                check=True,
            )
        invalid = fixtures / "invalid.yaml"
        beacon = (fixtures / "beacon.yaml").read_text(encoding="utf-8")
        expect_invalid(
            invalid,
            beacon.replace("!secret ble_presence_psk", '"too-short"'),
            "psk must contain exactly 64 hexadecimal characters",
        )
        receiver = (fixtures / "receiver.yaml").read_text(encoding="utf-8")
        expect_invalid(
            invalid,
            receiver
            + "    calibration:\n      datapoints:\n        - -80 -> 8\n        - -80 -> 4\n",
            "Calibration RSSI values must be unique",
        )
        multi = (fixtures / "multiple_beacons.yaml").read_text(encoding="utf-8")
        expect_invalid(
            invalid,
            multi.replace("ble_client_id: beacon_b_client", "ble_client_id: beacon_a_client"),
            "Each secure_ble_receiver must use a separate BLE client",
        )


if __name__ == "__main__":
    test_firmware_configs()
