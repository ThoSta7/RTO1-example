# RTO1-example: Zephyr auf dem ESP32-DevKitC

Beispielprojekt zur RTOS-Präsentation: Zephyr RTOS auf dem ESP32-DevKitC liest einen
DS18B20-Temperatursensor über 1-Wire aus und regelt damit eine Heizplatte (Zweipunktregelung).
Der ESP32 öffnet ein eigenes WLAN mit einer Webseite: Sie zeigt Temperatur und Verlauf, und dort
werden die beiden Schwellwerte eingestellt.

- Temperatur unter dem **unteren** Schwellwert: Heizplatte AN
- Heizplatte bleibt an, bis der **obere** Schwellwert erreicht ist, dann AUS
- Demo: Die Heizplatte ist nur eine Konsolenausgabe plus die LED an **GPIO 2 (D2)**

## 1. Systempakete installieren

Die benötigten Pakete (cmake, ninja, dtc, python3-venv usw.) stehen im
[Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html),
Abschnitt "Install dependencies" (Ubuntu, macOS, Windows).

## 2. Zephyr-Workspace einrichten

Alle Befehle im Workspace-Ordner ausführen, der Ort ist frei wählbar:

```bash
# 0  Workspace-Ordner anlegen
mkdir zephyrproject && cd zephyrproject

# 1  Python-Umgebung (venv) anlegen und aktivieren
python3 -m venv .venv
source .venv/bin/activate

# 2  west installieren
pip install west

# 3  Zephyr holen (mehrere GB)
west init -m https://github.com/zephyrproject-rtos/zephyr .
west update

# 4  Python-Pakete installieren, Zephyr bei CMake registrieren
west packages pip --install
west zephyr-export

# 5  Zephyr SDK installieren (Compiler, landet im Home-Ordner)
cd zephyr && west sdk install && cd ..
```

**Die venv wird nur einmal angelegt.** In jedem neuen Terminal nur aktivieren, sonst
findet das Terminal `west` nicht ([Getting Started Guide](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)):

```bash
cd zephyrproject && source .venv/bin/activate
```

## 3. Dieses Projekt holen

Im Ordner `zephyrproject/` (neben `zephyr/`, als Workspace Application):

```bash
git clone -b hello-world-basis https://github.com/ThoSta7/RTO1-example.git
```

Aufbau einer Zephyr-Anwendung ([Application Development](https://docs.zephyrproject.org/latest/develop/application/index.html)):

| Datei | Aufgabe |
|---|---|
| `CMakeLists.txt` | verbindet das Projekt mit Zephyrs Build-System |
| `app.overlay` | Devicetree: welche Hardware das Projekt nutzt |
| `prj.conf` | Kconfig: welche Software-Funktionen eingebaut werden |
| `src/main.c` | Quellcode der Anwendung, empfohlen im Unterordner `src/` |

## 4. Board finden

- Im [Board-Katalog](https://docs.zephyrproject.org/latest/boards/index.html) nach Name, Hersteller
  oder Hardware-Funktion filtern. Jede Board-Seite zeigt ein Foto zum Abgleich mit der eigenen Platine,
  z. B. [ESP32-DevKitC](https://docs.zephyrproject.org/latest/boards/espressif/esp32_devkitc/doc/index.html).
- Im Terminal alle passenden Board Targets auflisten
  ([west-Befehle](https://docs.zephyrproject.org/latest/develop/west/zephyr-cmds.html)):

  ```bash
  west boards -n esp32 -a
  ```

- **Immer den Abschnitt "System Requirements" der Board-Seite prüfen.** Dort steht, was zusätzlich
  installiert werden muss. Beim ESP32 sind das die "Binary Blobs" (einmalig):

  ```bash
  west blobs fetch hal_espressif
  ```

## 5. Sensor anschließen (DS18B20)

- VDD an 3V3, GND an GND
- DQ (Daten) an **GPIO 4**
- **4,7-kOhm-Pull-up** zwischen DQ und 3V3
  ([Binding zephyr,w1-gpio](https://github.com/zephyrproject-rtos/zephyr/blob/main/dts/bindings/w1/zephyr,w1-gpio.yaml))

LED für die Heizplatte: Board-LED an **GPIO 2 (D2)**, oder eine LED mit Vorwiderstand
(ca. 330 Ohm) zwischen GPIO 2 und GND.

## 6. Bauen, flashen, Ausgabe ansehen

Im Ordner `zephyrproject/`, venv aktiv
([Building, Flashing and Debugging](https://docs.zephyrproject.org/latest/develop/west/build-flash-debug.html)):

```bash
west build -p always -b esp32_devkitc/esp32/procpu RTO1-example
west flash
west espressif monitor
```

Erwartete Ausgabe im Monitor:

```
WLAN "Zephyr-Heizung" (Passwort zephyr1234), Webseite: http://192.168.4.1
Temp: 23.8 C  [20.0 .. 25.0]  Heizplatte: AUS
```

Dann mit Handy oder Laptop ins WLAN **Zephyr-Heizung** (Passwort `zephyr1234`) gehen und
**http://192.168.4.1** öffnen. Neue Schwellwerte erscheinen im Monitor als `Neue Schwellwerte: ...`.

## 7. Aufbau der Software (Threads und Kommunikation)

| Datei | Inhalt |
|---|---|
| `src/main.c` | Regel-Thread: Sensor lesen, Heizplatte schalten |
| `src/web.c` | Sende-Thread, Webserver, WLAN-Access-Point |
| `src/shared.h` | gemeinsame Daten beider Seiten |
| `src/index.html` | Webseite (wird beim Bauen gepackt und ins Programm eingebaut) |
| `sections-rom.ld` | Speicherbereich für die Adressen des Webservers |

```
 k_timer (alle 2 s)
      | k_sem_give
      v
 +---------------+  k_msgq (Messungen)  +--------------+  schreibt   +---------------+
 | Regel-Thread  | -------------------> | Sende-Thread | ----------> |    shared     |
 | Prio 5        |                      | Prio 7       |  Verlauf    |  (k_mutex)    |
 | Sensor + LED  |                      +--------------+             |               |
 |               | <-------------- liest Schwellwerte ---------------|  Schwellwerte |
 +---------------+                                                   |  Temperatur   |
                                                                     |  Verlauf      |
 Browser <--> HTTP-Server-Thread (Zephyr, kooperativ) <------------> |               |
              GET /data: lesen, POST /set: Schwellwerte schreiben    +---------------+
```

| Thread | Priorität | Aufgabe |
|---|---|---|
| HTTP-Server, Netzwerk-RX (Zephyr) | kooperativ (negativ) | Webseite ausliefern, Pakete empfangen |
| `main` | 0 | startet WLAN + Webserver, endet dann |
| `control_thread` | 5 | alle 2 s messen und regeln |
| `send_thread` | 7 | Messungen aus der Queue holen, Verlauf füllen |
| Idle | niedrigste | läuft, wenn nichts zu tun ist |

Kleinere Zahl = wichtiger. Negative Prioritäten sind **kooperativ**: Diese Threads werden nicht
unterbrochen, bis sie selbst warten. Positive Prioritäten sind **präemptiv**: Wird ein wichtigerer
Thread bereit, verdrängt er sofort den laufenden.

Die Kernel-Objekte im Code:

- **Semaphore** `tick_sem`: Der Timer gibt sie alle 2 s, der Regel-Thread wartet darauf. So läuft die
  Messung in einem festen Takt, auch wenn eine Messung mal länger dauert.
- **Message Queue** `measurement_queue`: Der Regel-Thread schickt jede Messung an den Sende-Thread.
  Er nutzt `K_NO_WAIT`: Bei voller Queue geht ein Wert verloren, die Regelung wartet aber nie.
- **Mutex** `shared_lock`: schützt die gemeinsamen Daten (Schwellwerte, Temperatur, Verlauf), auf
  die Regel-Thread, Sende-Thread und HTTP-Server zugreifen.

### Warum nur ein Kern?

Der ESP32 hat zwei Kerne. Zephyr kann beide als ein System nutzen (SMP), aber der WLAN-Treiber
des ESP32 unterstützt das nicht (`depends on !SMP` in `zephyr/drivers/wifi/esp32/Kconfig.esp32`:
"Only supported in single core mode"). Die Alternative wäre AMP: zwei getrennte Zephyr-Programme
(eines pro Kern), die über die IPM-Mailbox Daten austauschen (Vorlage:
`zephyr/samples/drivers/ipm/ipm_esp32`). Für die Demo reicht ein Kern mit Threads und Prioritäten,
denn das Regeln braucht nur wenige Millisekunden alle 2 Sekunden.

## Stolperfallen

- Kein Leerzeichen im Pfad zum Workspace oder Projekt
  ([Application Development](https://docs.zephyrproject.org/latest/develop/application/index.html))
- `build/` nicht ins Git (steht in `.gitignore`)
- Kommt im Monitor nur "Lesefehler": Verdrahtung prüfen (Pinbelegung des Sensors, Pin IO4, Pull-up an 3V3)
- Webseite lädt nicht: Das Handy verlässt manchmal WLANs ohne Internet. "Trotzdem verbinden" wählen
  bzw. mobile Daten kurz ausschalten.
