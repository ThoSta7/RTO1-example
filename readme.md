# RTO1-example: Zephyr auf dem ESP32-DevKitC

Beispielprojekt zur RTOS-Präsentation: Zephyr RTOS auf dem ESP32-DevKitC liest einen
DS18B20-Temperatursensor über 1-Wire aus und gibt die Temperatur alle 2 Sekunden
auf der seriellen Konsole aus.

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
Temp: 23.812500
```

## Stolperfallen

- Kein Leerzeichen im Pfad zum Workspace oder Projekt
  ([Application Development](https://docs.zephyrproject.org/latest/develop/application/index.html))
- `build/` nicht ins Git (steht in `.gitignore`)
- Kommt im Monitor nur "Lesefehler": Verdrahtung prüfen (Pinbelegung des Sensors, Pin IO4, Pull-up an 3V3)
