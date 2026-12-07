#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Compile the pinned Companion cache and native recovery path with host fault injection."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from test_pinned_native import unit


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("west", type=Path, help="Patched, built scratch West tree")
    parser.add_argument("--sanitizers", action="store_true")
    args = parser.parse_args()
    root = args.west / "zephyr/drivers/lora/native/common"
    companion = args.west / "zephcore/adapters/radio/LoRaRadio.cpp"
    fixture = Path(__file__).parent / "pinned/rx_recovery.cpp"
    source = fixture.read_text()
    source += unit(root / "lora_radio.c", ["lora_radio_configure"])
    source += unit(root / "lora_radio_zc.c",
                   ["zp_hw_rx_needs_config?", "lora_radio_zc_recv_async"])
    source += unit(companion, ["LoRaRadio::recoverRxState", "LoRaRadio::radioMaintenance"])
    source += "\n#undef LOG_INF\n#define LOG_INF(...) (void)who\n"
    source += unit(companion, ["LoRaRadio::configure"])
    flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-fno-pie", "-no-pie"] if args.sanitizers else []
    with tempfile.TemporaryDirectory(prefix="zp-rx-recovery-") as directory:
        test = Path(directory) / "rx_recovery"
        test.with_suffix(".cpp").write_text(source)
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *flags,
                        test.with_suffix(".cpp"), "-o", test], check=True)
        return subprocess.run([test], env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"},
                              check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
