# ZInkCore-Baseline 0A

ZInkCore `015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4`, Zephyr `add26c03d61f469481fefca6256da82a3aff831a`, originaler Patchsatz aus dem ZInkCore-Commit. Die [aufgelöste West-Liste](zinkcore-west-resolved.yml) stammt aus `west manifest --resolve` mit diesem App-Manifest und dem gepinnten Zephyr-Pin. Sie enthält auch Projekte, die für diese drei Boards nicht benötigt werden.

Werkzeuge im Lauf vom 7. Dezember 2026: West 1.5.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1, Zephyr SDK 1.0.1. Arm- und Xtensa-GCC 14.3.0. Der Pfad `ZEPHYR_SDK_INSTALL_DIR` muss die jeweilige Architektur enthalten. Für `heltec_wifi_lora32_v3/esp32s3/procpu` ist `xtensa-espressif_esp32s3_zephyr-elf-gcc` erforderlich. Der Build benötigt außerdem die HAL-Espressif-Blobs mit SHA-256 gemäß `modules/hal/espressif/zephyr/module.yml`. Im Offline-Lauf kamen Code und Blobs aus vorhandenen lokalen Caches. 73 Espressif-Blobs wurden vor Übernahme in die temporäre Kopie gegen das Modulmanifest geprüft.

## Isolierte Reproduktion

Vorausgesetzt sind Bash, die oben genannte Toolchain sowie die Python-Abhängigkeiten des gepinnten Zephyr- und ZInkCore-Stands. Der folgende Ablauf verwendet einen neuen West-Arbeitsbereich. Die Pfade in den ersten beiden Variablen an die vorhandenen Checkouts anpassen. Die referenzierten Firmwareprojekte werden nur gelesen. Für fehlende Modul-Caches lädt West die gepinnten Abhängigkeiten ab.

```bash
zinkcore_source=/path/to/ZInkCore
zephpacket_source=/path/to/ZephPacket
baseline_dir=$(mktemp -d)
git -C "$zinkcore_source" archive 015f9ce69c7a39bc1125f5e1722bbeec6e6d09a4 |
  tar -xf - -C "$baseline_dir"

mkdir "$baseline_dir/.west"
cp "$zephpacket_source/docs/baseline/zinkcore-west-resolved.yml" \
  "$baseline_dir/zephcore/zinkcore-west-resolved.yml"
cat > "$baseline_dir/.west/config" <<'CONFIG'
[manifest]
path = zephcore
file = zinkcore-west-resolved.yml

[zephyr]
base = zephyr
CONFIG

cd "$baseline_dir"
west update zephyr cmsis cmsis_6 hal_espressif hal_nordic hal_xtensa littlefs \
  lora-basics-modem loramac-node mbedtls mcuboot picolibc segger \
  tf-psa-crypto tf-psa-crypto-drivers zcbor
west config manifest.file west.yml
west blobs fetch hal_espressif

python3 zephcore/scripts/board_manifest.py check
python3 tests/run.py run
# ZEPHYR_SDK_INSTALL_DIR auf SDK 1.0.1 mit passendem Compiler setzen.
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
for board in thinknode_m1 t1000_e; do
  west build -p always -b "$board" -d "build-$board-companion" zephcore
  west build -p always -b "$board" -d "build-$board-repeater" zephcore \
    -- -DEXTRA_CONF_FILE=boards/common/repeater.conf
done
# Falls separat installiert, für die beiden folgenden Befehle das Xtensa-SDK wählen.
west build -p always -b heltec_wifi_lora32_v3/esp32s3/procpu \
  -d build-heltec-v3-companion zephcore --sysbuild
west build -p always -b heltec_wifi_lora32_v3/esp32s3/procpu \
  -d build-heltec-v3-repeater zephcore --sysbuild \
  -- -DEXTRA_CONF_FILE=boards/common/repeater.conf
```

Der lokale Offline-Lauf legte für die 16 verwendeten Projekte isolierte Git-Checkouts direkt an den aufgelösten Commits an. Die App wendet ihre Patches beim Konfigurieren auf diese Checkouts an. Vorhandene gepatchte Build-Arbeitsbäume dienen deshalb nicht als Quellstand für die Reproduktion.

Je Build App- und bei Sysbuild MCUboot-`.config`, Devicetree, Linker-Map, Toolchain und Artefakt-Hashes sichern. Ein Hashvergleich über unabhängige Hostsysteme und ein Hardwaretest gehören zu späteren Nachweisen. Die Heltec-ZInkCore-Companion-Baseline verwendet die bisherigen Board-Defaults. Getrennte ZInkCore-Transport-Baselines ergänzen die Board-Defaults für den späteren Vergleich mit den ZephPacket-Dual-Profilen. [Projektstand](../../PROJECT_STATUS.md) · [Heltec-Buildmatrix](../RESOURCE_BUDGET.md#heltec-v3-buildmatrix)

## Ergebnis des Baseline-Laufs

Alle sechs App-Builds sind durchgelaufen. `tests/run.py run` meldete 268/268, der Boardmanifest-Check 47 Manifeste ohne Fehler. Die [SHA-256-Werte der erzeugten Images](zinkcore-artifacts.sha256) beziehen sich auf die zum Log gehörenden Buildverzeichnisse.

| Ziel | Rolle | Linker-Flash | Linker-RAM bzw. DRAM |
| --- | --- | ---: | ---: |
| ThinkNode M1 | Companion | 503.872 B | 226.272 B RAM von 256 KiB |
| ThinkNode M1 | Repeater | 301.064 B | 92.060 B RAM von 256 KiB |
| SenseCAP T1000-E | Companion | 386.156 B | 218.080 B RAM von 256 KiB |
| SenseCAP T1000-E | Repeater | 249.500 B | 88.220 B RAM von 256 KiB |
| Heltec V3 | Companion | 1.026.500 B | 379.808 B DRAM von 380.672 B |
| Heltec V3 | Repeater | 886.532 B | 276.448 B DRAM von 380.672 B |

Heltec-Zahlen sind die App-Linkerregionen `FLASH` und `dram0_0_seg`, bei MCUboot-Sysbuild. Beim Companion sind im Ausgangsprofil Bluetooth und Wi-Fi gesetzt, das Kontaktlimit ist 120. Die gemeldete DRAM-Linkerregion lässt rechnerisch 864 B Platz. Das ist keine Messung des freien Laufzeit-Heaps oder der Stackreserven. M1 und T1000-E haben in den passenden Companion-`.config` jeweils 350 Kontakte. Die vorhandenen Kontaktlimits änderten sich in diesen Baseline-Builds nicht.

Der erste Heltec-Versuch traf auf ein SDK ohne ESP32-S3-Compiler. Beim zweiten fehlten die HAL-Blobs im isolierten Checkout. Mit dem vorhandenen Xtensa-SDK und den manifestgeprüften Espressif-Blobs liefen beide Rollen durch. Dafür waren weder Quelländerungen noch Funkbetrieb erforderlich.

## Heltec V3 Transport-Baselines

Die beiden Builds wurden in separaten Buildverzeichnissen im vorhandenen temporären 0A-West-Arbeitsbereich erstellt. Die archivierte ZInkCore-App, die West-Pins, die bereits angewendeten 0A-Patches und die Espressif-Blobs stammen aus demselben Lauf. Die acht 0A-Image-Hashes wurden vor dem Abschluss erneut bestätigt. Der zusätzliche Lauf verwendete auf Linux x86_64 West 1.5.0, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1 und Zephyr SDK 1.0.1 mit Xtensa-GCC 14.3.0. Die Boardsuite und Hostsuite bestanden erneut mit 47 Manifesten und 268/268 Tests.

Im vorbereiteten 0A-Arbeitsbereich mit dem Xtensa-SDK gesetzt reproduzieren diese Befehle beide Profile.

```bash
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export CMAKE_BUILD_PARALLEL_LEVEL=5 PYTHONDONTWRITEBYTECODE=1 CCACHE_DISABLE=1
profiles="$zephpacket_source/docs/baseline/heltec-v3"
west build -p always -b heltec_wifi_lora32_v3/esp32s3/procpu \
  -d build-heltec-v3-ble zephcore --sysbuild -- "-DEXTRA_CONF_FILE=$profiles/ble/wifi_companion.conf"
west build -p always -b heltec_wifi_lora32_v3/esp32s3/procpu \
  -d build-heltec-v3-wifi zephcore --sysbuild -- "-DEXTRA_CONF_FILE=$profiles/wifi/wifi-only.conf"
python3 zephcore/scripts/board_manifest.py check
python3 tests/run.py run
```

Beim BLE-Profil ersetzt der Basename `wifi_companion.conf` die automatische Aktivierung des ZInkCore-Fragments. Damit gilt wieder der ESP32-S3-Standardheap. Das Wi-Fi-Profil behält das automatische Wi-Fi/TCP-Fragment und setzt `CONFIG_BT=n`. Der vorhandene Kconfig-Default aktiviert dadurch auch UART. Kconfig meldet im Wi-Fi-Lauf erwartete Warnungen über Bluetooth-Einstellungen der gemeinsamen Fragmente, deren Abhängigkeit entfällt. Maßgeblich sind die aufgelöste Konfiguration und die im ELF und der finalen Map belegten Komponenten. Alle drei Builds verwenden die gleichen Flash-Partitionen und lassen das Kontaktlimit sowie die Offline-Queue beim Board-Default.

Die [Linker- und Konfigurationsauszüge](heltec-v3/link-evidence.txt) enthalten auch die verwendeten West-Modulrevisionen. Die [Image-Hashes](heltec-v3/artifacts.sha256) erfassen beide App- und MCUboot-Artefakte dieses Laufs. Vollständige Logs und ungekürzte `.config`, Devicetree, ELF und Linker-Map liegen lokal unter `/tmp/zephpacket-0a.buJwYr` in den zugehörigen Buildverzeichnissen. Beide Profile wurden ausschließlich gebaut und statisch geprüft. [Ressourcenvergleich](../RESOURCE_BUDGET.md#heltec-v3-transport-baselines)
