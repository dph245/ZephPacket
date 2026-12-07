#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile selected pinned driver functions with deterministic host peripherals."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def definition(source, name, optional=False):
    """Preserve the complete definition and fail on an unexpected source shape."""
    pattern = rf"^(?:static )?(?:inline )?(?:[a-z_][a-z0-9_]* )?{name}\b[^;{{]*\{{.*?^\}}"
    match = re.search(pattern, source, re.MULTILINE | re.DOTALL)
    if match is None:
        if optional:
            return ""
        raise ValueError(f"Definition missing: {name}")
    return match[0] + (";" if name.startswith("struct ") else "") + "\n"


def unit(path, names):
    source = path.read_text()
    return "".join(definition(source, name.rstrip("?"), name.endswith("?")) for name in names)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("west", type=Path, help="Patched, built scratch West tree")
    irq_cases = ("lr1110-irq-race", "lr1110-irq-read", "lr1110-irq-status",
                 "lr1110-irq-repeat", "lr1110-irq-incomplete", "lr1110-irq-header-error")
    chip_cases = ("lr1110-command", "lr1110-clear", "lr1110-reset", "lr1110-rebuild",
                  "lr1110-cad-command", *irq_cases)
    parser.add_argument("case", choices=["lr1110", "lr1110-routing", *chip_cases,
                                         "spim", "spim-nss", "spim-display",
                                         "spim-display-cache", "spim-display-busy", "cad"])
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[3])
    parser.add_argument("--sanitizers", action="store_true")
    parser.add_argument("--ticks", type=int, choices=[10000, 32768], default=10000)
    args = parser.parse_args()
    fixture_dir = Path(__file__).parent / "pinned"
    fixture_name = args.case.split("-")[0]
    fixture = (fixture_dir / f"{fixture_name}.c").read_text()
    if args.case == "lr1110-routing":
        fixture = "#define ROUTING_CASE\n" + fixture
    elif args.case in chip_cases:
        fixture = (f"#define CHIP_CASE 1\n#define RESET_CASE {int(args.case.endswith('reset'))}\n"
                   f"#define REBUILD_CASE {int(args.case.endswith('rebuild'))}\n"
                   f"#define CAD_COMMAND_CASE {int(args.case == 'lr1110-cad-command')}\n"
                   f"#define IRQ_CASE {irq_cases.index(args.case) + 1 if args.case in irq_cases else 0}\n"
                   f"#define CLEAR_CASE {int(args.case.endswith('clear'))}\n" + fixture)
    elif args.case.startswith("spim-display"):
        fixture = (f"#define DISPLAY_CASE\n#define CACHE_CASE {int(args.case.endswith('cache'))}\n"
                   f"#define BUSY_CASE {int(args.case.endswith('busy'))}\n"
                   + fixture)
    elif args.case == "spim-nss":
        fixture = "#define NSS_CASE\n" + fixture
    radio = args.repo / "integration/zephyr/hardware"
    zephyr = args.west / "zephyr"

    if fixture_name == "lr1110":
        driver = zephyr / "drivers/lora/lr11xx"
        driver_source = (driver / "lr11xx_lora.c").read_text()
        chip_case = args.case in chip_cases
        source = ""
        if "static int lr11xx_read_irq(" in driver_source:
            fixture = "#define CHECKED_IRQ 1\n" + fixture
        if chip_case:
            hal = driver / "lr11xx_hal_zephyr.c"
            source += unit(hal, ["lr11xx_spi_transfer?", "lr11xx_check_write?",
                                 "lr11xx_needs_write_status?", "lr11xx_hal_write",
                                 "lr11xx_hal_direct_read"])
            vendor = (args.west / "modules/lib/lora-basics-modem/lbm_lib/smtc_modem_core"
                      / "radio_drivers/lr11xx_driver/src/lr11xx_system.c")
            source += unit(vendor, ["lr11xx_system_clear_reset_status_info",
                                    "lr11xx_system_set_standby", "lr11xx_system_set_dio_irq_params",
                                    "lr11xx_system_clear_irq_status"])
        source += unit(driver / "lr11xx_lora.c", [
            "lr11xx_status", "lr11xx_status_ok?", "lr11xx_read_status?", "lr11xx_config_write?",
            "lr11xx_ack_reset?", "lr11xx_ack_current_reset?", "lr11xx_block_rx?", "lr11xx_clear_irq?",
            "lr11xx_route_dio1?", "lr11xx_apply_modem_config", "lr11xx_apply_rx_boost?",
            "lr11xx_rx_prepare", "lr11xx_standby_status?", "lr11xx_stop",
            "lr11xx_read_irq?", "lr11xx_irq_finish?", "lr11xx_irq_get",
            "lr11xx_zc_irq_clear", "lr11xx_candidate_disarm?",
            "lr11xx_candidate_fence", "lr11xx_candidate_read_irq?",
            "lr11xx_candidate_verify_standby?", "lr11xx_rx_enter_standby",
            "lr11xx_rx_irq_arm?", "lr11xx_start_single_rx?", "lr11xx_rx_start",
            "lr11xx_rx_duty_cycle_start",
            "lr11xx_zc_cad_rx_arm",
        ])
        source = unit(radio / "cad.c", ["zp_hw_dio_arm?"]) + source
        if args.case == "lr1110-irq-header-error":
            source += unit(driver / "lr11xx_lora.c", ["lr11xx_sleep", "lr11xx_rx_read"])
        if chip_case and "static int lr11xx_config_recover(" in driver_source:
            fixture = "#define CHECKED_RECOVERY 1\n" + fixture
            source += unit(driver / "lr11xx_lora.c", ["lr11xx_hardware_reset?", "lr11xx_recover?",
                                                        "lr11xx_hw_init", "lr11xx_config_recover"])
        if args.case != "lr1110":
            source += unit(driver / "lr11xx_lora.c", ["lr11xx_apply_config"])
            source += unit(radio / "cad.c", ["zp_hw_cad_recover"])
            source += unit(zephyr / "drivers/lora/native/common/lora_radio.c",
                           ["lora_radio_configure"])
    elif fixture_name == "spim":
        source = unit(zephyr / "drivers/spi/spi_nrfx_spim_common.c",
                      ["spi_nrfx_spim_common_cs_set", "spi_nrfx_spim_common_cs_clear",
                       "spi_nrfx_spim_common_transfer_stop"])
        source += unit(zephyr / "drivers/spi/spi_nrfx_spim.c", [
            "struct driver_data", "spim_deselect?", "spim_restore_nss?", "transfer_end",
            "transfer_start", "spim_wake_handler", "spim_evt_handler", "transceive_with_nss?",
            "transceive", "driver_api_transceive", "zp_nrfx_spim_manual_nss?",
            "driver_api_release",
        ])
        if args.case == "spim-nss":
            hal = zephyr / "drivers/lora/lr11xx/lr11xx_hal_zephyr.c"
            source += "".join(re.findall(r"^#define LR11XX_(?:STAT1|CMD_STATUS|READ_ATTEMPTS).*\n",
                                         hal.read_text(), re.MULTILINE))
            source += unit(hal, [
                "check_device_ready", "lr11xx_spi_transfer?", "lr11xx_check_write?",
                "lr11xx_needs_write_status?", "lr11xx_hal_write",
                "lr11xx_hal_read", "lr11xx_hal_direct_read", "lr11xx_hal_abort_blocking_cmd",
            ])
        elif args.case.startswith("spim-display"):
            source += unit(zephyr / "drivers/mipi_dbi/mipi_dbi_spi.c", ["mipi_dbi_spi_release"])
            source += unit(zephyr / "include/zephyr/drivers/mipi_dbi.h", ["mipi_dbi_release"])
            source += unit(zephyr / "drivers/display/ssd16xx.c",
                           ["ssd16xx_busy_wait", "ssd16xx_write_cmd", "ssd16xx_read_cmd"])
            display = args.west / "zephcore/helpers/ui/display.c"
            if "static bool epd_frame_cache_valid;" in display.read_text():
                fixture = "#define DISPLAY_CACHE_VALIDITY 1\n" + fixture
            source += unit(display, ["mc_display_finalize"])
    else:
        header = (radio / "cad.h").read_text()
        source = re.sub(r"^#include .*\n", "", header, flags=re.MULTILINE)
        source += re.sub(r"^#include .*\n", "", (radio / "cad.c").read_text(), flags=re.MULTILINE)
        fixture = f"#define FIXED {int('minimum_us' in header)}\n" + fixture

    with tempfile.TemporaryDirectory(prefix="zp-native-contract-") as directory:
        test = Path(directory) / "test.c"
        executable = test.with_suffix("")
        test.write_text(fixture.replace("/* DRIVER SOURCE */", source))
        sanitizer_flags = ["-g", "-fno-pie", "-no-pie", "-fsanitize=address,undefined"] \
            if args.sanitizers else []
        subprocess.run(["cc", *sanitizer_flags, "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-unused-variable",
                        "-I", str(fixture_dir.parent.parent), f"-DCONFIG_SYS_CLOCK_TICKS_PER_SEC={args.ticks}",
                        str(test), "-o", str(executable)], check=True)
        return subprocess.run([executable], check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
