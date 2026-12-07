# SX1262 und LR1110 – Offline-Entwicklung

`irq_snapshot.c` interpretiert die IRQ-Wörter für eine laufende CAD- oder TX-Operation. Der Offline-Test prüft einzelne Registerwerte, Fehler, gleichzeitig gesetzte Flags und ein unbekanntes bzw. geändertes LR1110-Resetfeld. Die Bits stammen aus dem in der 0A-Baseline gepinnten Zephyr-Header `drivers/lora/native/sx126x/sx126x_regs.h` und dem gepinnten LoRa Basics Modem-Modul, `lr11xx_system_types.h`. Quellcode und synthetische Registerwerte sind MIT-lizenziert. Es gibt keine zusätzliche Abhängigkeit im Build.

```bash
cd integration/zephyr/active
cc -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie \
  irq_snapshot.c test_irq_snapshot.c -o /tmp/zp-active-irq-test
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/zp-active-irq-test
```

Der nächste Offline-Schritt ist ein Fake-SPI/DIO-Backend, das pro Chip belegte Befehlsantworten und Fehler in den Zephyr-Ereignispfad einspeist. Der spätere Adapter braucht einen einzigen Besitzer für Konfiguration und SPI, Operations- und Tokengrenzen gegen alte IRQs sowie eine Capture-Ablage mit ursprünglicher Zeitbasis. Beim LR1110 ist das gelesene Resetfeld zu sichern. Beim SX1262 sind Modusprüfung, IRQ-Lesen und IRQ-Löschen getrennte Befehle. Konflikte zwischen IRQ-Evidenz und Funkruhe sowie der Ablauf strikt nach der inklusiven IRQ-Grenze sind gegen den Managervertrag zu prüfen.

Ein IRQ-Wort allein qualifiziert kein physisches TX-Ende, keinen T1-Bezug und keine Funkruhe. Die Decoder werden ausschließlich im Hosttest gebaut. Die physische TX-Sperre bleibt geschlossen. Die Zusammenführung setzt die unabhängige Freigabe des korrigierten passiven Stands voraus. [Hardware-Prüfkriterien](../../../docs/TEST_STRATEGY.md#tx-stopp-auf-sx1262-und-lr1110)
