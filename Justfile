default:
    @just --list

install:
    uv sync --locked
    uv run --locked pre-commit install

check: lint typecheck config-check test-cpp

lint:
    uv run --locked ruff check
    uv run --locked ruff format --check
    uv run --locked yamllint .
    uv run --locked clang-format --dry-run --Werror components/*/*.cpp components/*/*.h tests/*.cpp tests/support/esphome/*/*.h tests/support/esphome/components/*/*.h

format:
    uv run --locked ruff check --fix
    uv run --locked ruff format
    uv run --locked clang-format -i components/*/*.cpp components/*/*.h tests/*.cpp tests/support/esphome/*/*.h tests/support/esphome/components/*/*.h

typecheck:
    uv run --locked ty check

config-check:
    uv run --locked python tests/check_configs.py

test: config-check test-cpp

firmware role:
    uv run --locked esphome compile "tests/firmware/{{role}}.yaml"

tidy-host:
    cmake -S tests -B build/tests -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    uv run --locked clang-tidy -p build/tests tests/*.cpp components/secure_ble_presence/protocol.cpp components/secure_ble_receiver/rssi_sensor.cpp

tidy-firmware database:
    uv run --locked python scripts/tidy_firmware.py "{{database}}"

test-cpp:
    cmake -S tests -B build/tests
    cmake --build build/tests
    ctest --test-dir build/tests --output-on-failure
