# Klaxytris

## Debug-Build

Unter Linux erzeugt `make debug` das Debug-ROM `klaxytris-debug.nes` und die
zugehörige Datei `klaxytris-debug.nes.elf`. Der normale Build mit `make`
erzeugt weiterhin `klaxytris.nes`.

Beide Builds verwenden `-Os`; der Debug-Build enthält zusätzlich Debug-Symbole
und Assertions. Die zusätzlichen Prüfungen können das Timing beeinflussen.
Falls das LLVM-MOS-SDK noch nicht unter `../llvm-mos` vorhanden ist, lädt das
Makefile es herunter. Ein anderer SDK-Pfad kann mit `LLVM_MOS` angegeben werden.

## Highscores zwischen Builds

Die Highscores liegen im batteriegepufferten PRG-RAM. Emulatoren speichern
dieses RAM oft getrennt nach ROM-Datei; dadurch kann `klaxytris-debug.nes` mit
leeren Highscores starten, obwohl `klaxytris.nes` bereits welche hat. Um sie zu
übernehmen, kopiere bei geschlossenem Emulator dessen SRAM-Speicherdatei des
Release-ROMs zur entsprechenden Speicherdatei des Debug-ROMs oder konfiguriere
beide ROMs so, dass sie dieselbe SRAM-Datei verwenden. Speicherdatei und
Speicherort hängen vom Emulator ab.

## Fehlgeschlagene Assertion in FCEUX finden

Eine fehlgeschlagene `KL_ASSERT` oder ein erreichtes `KL_UNREACHABLE` zeigt
einen Fehlerbildschirm mit der Quelltextzeile an. Setze das Spiel zurück, um es
neu zu starten. Die Zeile wird außerdem in `kl_failure_line` gespeichert und
das Spiel in `kl_debug_fail` angehalten. Für die Untersuchung im Debugger
verwende das ROM, die ELF-Datei und den Quelltext desselben Builds:

1. Erzeuge den Debug-Build:

   ```sh
   make debug
   ```

2. Ermittle die RAM-Adresse von `kl_failure_line`:

   ```sh
   ../llvm-mos/bin/llvm-nm klaxytris-debug.nes.elf | grep kl_failure_line
   ```

   Bei einem abweichenden `LLVM_MOS`-Pfad verwende dessen `bin/llvm-nm`.
   Beispielsweise bedeutet `000003a8 b kl_failure_line` die Adresse `03A8`.

3. Ermittle die Adresse der Endlosschleife **nach** dem Speichern der Zeile:

   ```sh
   ../llvm-mos/bin/llvm-objdump -d --disassemble-symbols=kl_debug_fail klaxytris-debug.nes.elf
   ```

   Suche am Ende von `kl_debug_fail` nach einem `jmp`, der auf seine eigene
   Adresse springt. Diese Adresse ist das Ziel für den Breakpoint. Verwende
   nicht den Funktionseintritt: Dort wurde die Zeile noch nicht gespeichert.

4. Öffne `klaxytris-debug.nes` und den Debugger in FCEUX. Füge unter
   **Breakpoints → Add** einen **Execute**-Breakpoint an der Adresse der
   Endlosschleife hinzu und wähle **Run**.

5. Wenn der Breakpoint trifft, öffne den Hex Editor und lies im NES-/CPU-Speicher
   die beiden Bytes ab der Adresse von `kl_failure_line`. Die Zeilennummer ist
   eine 16-Bit-Zahl in Little-Endian-Reihenfolge: Stehen dort beispielsweise
   `15 02`, entspricht das `0x0215`, also Zeile **533** in `klaxytris.c`.

Adressen und Zeilennummern können sich bei jedem Neubau ändern. Ermittle sie
deshalb erneut, wenn du ein neues ROM verwendest.
