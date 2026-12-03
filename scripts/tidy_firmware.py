import argparse
import json
import re
import shlex
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory
from typing import NotRequired, TypedDict

ROOT = Path(__file__).resolve().parents[1]
COMPONENTS = {"secure_ble_presence", "secure_ble_beacon", "secure_ble_receiver"}
GCC_ONLY = {
    "-fno-tree-switch-conversion",
    "-fno-shrink-wrap",
    "-freorder-blocks",
    "-fstrict-volatile-bitfields",
    "-mno-target-align",
    "-mlongcalls",
}


class CompileCommand(TypedDict):
    directory: str
    file: str
    command: NotRequired[str]
    arguments: NotRequired[list[str]]


def compiler_includes(compiler: str) -> list[str]:
    result = subprocess.run(
        [compiler, "-E", "-v", "-x", "c++", "-"],
        input="",
        capture_output=True,
        text=True,
        check=True,
    )
    _, marker, search = result.stderr.partition("#include <...> search starts here:")
    if not marker:
        raise ValueError(f"No system include search paths reported by {compiler}")
    paths = search.split("End of search list.", 1)[0].splitlines()
    return [part for path in paths if path.strip() for part in ("-isystem", path.strip())]


def clang_flags(flags: list[str], directory: Path) -> list[str]:
    expanded = []
    for flag in flags:
        if flag.startswith("@"):
            expanded.extend(shlex.split((directory / flag[1:]).read_text(encoding="utf-8")))
        else:
            expanded.append(flag)

    result = []
    for flag in expanded:
        if flag in GCC_ONLY or flag.startswith(
            ("-Werror", "-mtune=esp", "-mfix-esp", "-fdebug-prefix-map=")
        ):
            continue
        if flag.startswith("-march=rv32"):
            flag = re.sub(r"_xesp[a-z0-9]+", "", flag)
        result.append(flag)
    return result


def firmware_commands(database: Path) -> list[CompileCommand]:
    commands: list[CompileCommand] = json.loads(database.read_text(encoding="utf-8"))
    adapted: list[CompileCommand] = []
    includes: dict[str, list[str]] = {}
    for entry in commands:
        source = Path(entry["directory"]) / entry["file"]
        if source.parent.name not in COMPONENTS or source.parent.parent.name != "components":
            continue
        arguments = entry.get("arguments") or shlex.split(entry["command"])
        compiler, *flags = arguments
        driver = Path(compiler).name
        if driver.startswith("riscv32-"):
            target = ["--target=riscv32-unknown-elf"]
        elif driver.startswith("xtensa-"):
            # ESPHome analyzes ESP32/S3 as 32-bit targets using the Xtensa SDK headers.
            target = [
                "--target=i386-unknown-elf",
                "-U__i386__",
                "-U__x86_64__",
                "-D__XTENSA__",
                "-D__XTENSA_EL__",
                "-D_LIBC",
            ]
        else:
            raise ValueError(f"Unsupported ESP-IDF compiler: {driver}")
        if compiler not in includes:
            includes[compiler] = compiler_includes(compiler)
        adapted.append(
            {
                "directory": entry["directory"],
                "file": str(source),
                "arguments": [
                    "clang++",
                    *target,
                    "-nostdinc++",
                    "-fno-cxx-modules",
                    "-Wno-unknown-warning-option",
                    *includes[compiler],
                    *clang_flags(flags, Path(entry["directory"])),
                ],
            }
        )
    if not adapted:
        raise ValueError(f"No Secure BLE Presence source files in {database}")
    return adapted


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Analyze Secure BLE Presence sources from an ESP-IDF build"
    )
    parser.add_argument("database", type=Path, help="path to the build's compile_commands.json")
    database = parser.parse_args().database
    commands = firmware_commands(database)
    with TemporaryDirectory() as temp:
        (Path(temp) / "compile_commands.json").write_text(json.dumps(commands), encoding="utf-8")
        subprocess.run(
            [
                "clang-tidy",
                "--config-file",
                str(ROOT / ".clang-tidy"),
                "-p",
                temp,
                *(entry["file"] for entry in commands),
            ],
            check=True,
        )


if __name__ == "__main__":
    main()
