#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compare the SX1262 P1 diagnostics with the acceptance baseline under scripted faults."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from test_pinned_native import unit


def without_includes(text):
    return re.sub(r"^#include .*\n", "", text, flags=re.MULTILINE)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("diagnosis", type=Path)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("baseline_repo", type=Path)
    parser.add_argument("--ticks", type=int, choices=[10000, 32768], default=10000)
    parser.add_argument("--sanitizers", action="store_true")
    parser.add_argument("--status-fix", action="store_true",
                        help="Also test the Heltec STBY_RC/status-1 exception against the prior build")
    args = parser.parse_args()
    directory = Path(__file__).resolve().parent
    repo = directory.parents[2]
    fixture = directory / "pinned/sx1262_p1.c"
    prefix = (directory / "pinned/cad.c").read_text().split("/* DRIVER SOURCE */")[0]
    prefix = prefix.replace("struct device { int fake; };", "struct device { const void *config; };")
    prefix = prefix.replace("static const struct device chip = {0};",
                            "static const struct sx126x_hal_config radio_config;\n"
                            "static const struct device chip = {&radio_config};")
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-fno-pie", "-no-pie"] if args.sanitizers else []

    with tempfile.TemporaryDirectory(prefix="zp-sx1262-p1-") as work:
        binaries = []
        for west, source_repo, diagnosis in ((args.baseline, args.baseline_repo, False),
                                             (args.diagnosis, repo, True)):
            hardware = source_repo / "integration/zephyr/hardware"
            driver = west / "zephyr/drivers/lora/native/sx126x"
            source = ""
            if diagnosis:
                source += without_includes((hardware / "sx1262_p1.h").read_text())
                source += without_includes((hardware / "sx1262_p1.c").read_text())
            source += without_includes((hardware / "cad.h").read_text())
            source += without_includes((hardware / "cad.c").read_text())
            source += unit(driver / "sx126x_hal_common.c", [
                "spi_transfer", "sx126x_hal_wait_busy", "sx126x_candidate_irq",
                "sx126x_candidate_status", "sx126x_hal_write_cmd",
            ])
            source += unit(driver / "sx126x_zc.c", [
                "sx126x_candidate_verify_standby", "sx126x_candidate_read_irq",
                "sx126x_candidate_disarm", "sx126x_candidate_fence",
                "sx126x_candidate_prepare", "sx126x_candidate_trigger", "sx126x_zc_cad_stop",
            ])
            path = Path(work) / ("diagnosis.c" if diagnosis else "baseline.c")
            path.write_text(prefix + fixture.read_text().replace("/* DRIVER SOURCE */", source))
            exe = path.with_suffix("")
            defines = ["-DZP_SX1262_P1=1", "-DZP_P1_HOST_TEST"] if diagnosis else []
            subprocess.run(["cc", *flags, *defines, "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-unused-variable",
                            "-I", str(directory.parent),
                            f"-DCONFIG_SYS_CLOCK_TICKS_PER_SEC={args.ticks}",
                            path, "-o", exe], check=True)
            binaries.append(exe)
        for scenario in range(14):
            baseline, diagnosis = (subprocess.check_output([exe, str(scenario)]) for exe in binaries)
            if baseline != diagnosis:
                raise RuntimeError(f"Different command, GPIO, time or result in case {scenario}")
        if args.status_fix:
            for scenario in range(14, 24):
                baseline = subprocess.check_output([binaries[0], str(scenario), "prior"])
                fixed = subprocess.check_output([binaries[1], str(scenario), "fixed"])
                if scenario not in (14, 15, 19) and fixed != baseline:
                    raise RuntimeError(f"Different command or GPIO sequence in status case {scenario}")
            print(f"10 SX1262 status cases at {args.ticks} ticks/s passed against the prior driver")
    print(f"14 SX1262 P1 cases at {args.ticks} ticks/s matched acceptance bus traces and results")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
