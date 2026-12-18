/*
 * Teil 1: Regel-Thread
 * Liest alle 2 s den DS18B20 und schaltet die Heizplatte (hier: LED + Konsole)
 * mit einer Zweipunktregelung zwischen unterem und oberem Schwellwert.
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/gpio.h>
#include <stdlib.h>
#include "shared.h"

static const struct device *const temp_sensor = DEVICE_DT_GET(DT_NODELABEL(ds18b20));
static const struct gpio_dt_spec heater_led = GPIO_DT_SPEC_GET(DT_NODELABEL(heater_led), gpios);

/* ---- Kernel-Objekte (statisch angelegt, schon beim Start vorhanden) ---- */

/* Mutex: schuetzt "shared" vor gleichzeitigem Zugriff mehrerer Threads */
K_MUTEX_DEFINE(shared_lock);

/* Message Queue: Regel-Thread -> Sende-Thread, Platz fuer 10 Messungen */
K_MSGQ_DEFINE(measurement_queue, sizeof(struct measurement), 10, 4);

/* Semaphore: der Timer "gibt" sie alle 2 s, der Regel-Thread "nimmt" sie */
K_SEM_DEFINE(tick_sem, 0, 1);

static void tick(struct k_timer *timer)
{
	k_sem_give(&tick_sem); /* laeuft im Interrupt: nur kurz signalisieren */
}
K_TIMER_DEFINE(tick_timer, tick, NULL);

/* Startwerte der Schwellwerte: 20,0 °C und 25,0 °C */
struct shared_data shared = {
	.lower = 200,
	.upper = 250,
};

/* ---- Regel-Thread: hoechste Prioritaet unserer Threads ---- */

static void control_thread(void)
{
	bool heating = false;

	if (!device_is_ready(temp_sensor) || !gpio_is_ready_dt(&heater_led)) {
		printk("Sensor oder LED nicht bereit\n");
		return;
	}
	gpio_pin_configure_dt(&heater_led, GPIO_OUTPUT_INACTIVE);
	k_timer_start(&tick_timer, K_SECONDS(2), K_SECONDS(2));

	while (1) {
		/* Schlafen, bis der Timer die Semaphore gibt (fester 2-s-Takt) */
		k_sem_take(&tick_sem, K_FOREVER);

		/* 1. Temperatur messen */
		struct sensor_value val;

		if (sensor_sample_fetch(temp_sensor) != 0 ||
		    sensor_channel_get(temp_sensor, SENSOR_CHAN_AMBIENT_TEMP, &val) != 0) {
			printk("Lesefehler\n");
			continue;
		}
		int temp = sensor_value_to_deci(&val); /* 23,5 °C -> 235 */

		/* 2. Schwellwerte holen (die setzt der Webserver) */
		k_mutex_lock(&shared_lock, K_FOREVER);
		int lower = shared.lower;
		int upper = shared.upper;
		k_mutex_unlock(&shared_lock);

		/* 3. Zweipunktregelung mit Hysterese */
		if (temp < lower) {
			heating = true;
		} else if (temp >= upper) {
			heating = false;
		}
		/* dazwischen: Zustand bleibt, wie er ist */

		/* 4. Heizplatte schalten (Demo: LED an D2 + Konsolenausgabe) */
		gpio_pin_set_dt(&heater_led, heating);
		printk("Temp: %d.%d C  [%d.%d .. %d.%d]  Heizplatte: %s\n",
		       temp / 10, abs(temp % 10), lower / 10, lower % 10,
		       upper / 10, upper % 10, heating ? "AN" : "AUS");

		/* 5. Messung an den Sende-Thread schicken.
		 * K_NO_WAIT: ist die Queue voll, geht der Wert verloren,
		 * aber die Regelung wartet nie auf den Webserver.
		 */
		struct measurement m = { .temp = temp, .heating = heating };

		k_msgq_put(&measurement_queue, &m, K_NO_WAIT);
	}
}

/* Stack 2048 Byte, Prioritaet 5 (kleinere Zahl = wichtiger) */
K_THREAD_DEFINE(control_tid, 2048, control_thread, NULL, NULL, NULL, 5, 0, 0);

int main(void)
{
	/* main startet nur noch WLAN und Webserver, die Regelung laeuft schon */
	web_start();
	return 0;
}
