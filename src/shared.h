/*
 * Gemeinsame Daten von Regel-Thread (main.c) und Webserver (web.c).
 *
 * Alle Temperaturen sind ganze Zahlen in 0,1 °C (235 = 23,5 °C).
 * So braucht der Code keine Kommazahlen.
 */
#ifndef SHARED_H
#define SHARED_H

#include <zephyr/kernel.h>

#define HISTORY_LEN 120 /* 120 Messwerte * 2 s = 4 Minuten Verlauf */

/* Eine Messung: wird vom Regel-Thread ueber die Message Queue geschickt */
struct measurement {
	int16_t temp;
	bool heating;
};

/* Daten, auf die beide Seiten zugreifen. Nur mit gesperrtem Mutex lesen/schreiben! */
struct shared_data {
	int lower;   /* unterer Schwellwert: darunter Heizplatte AN */
	int upper;   /* oberer Schwellwert: ab hier Heizplatte AUS */
	int temp;    /* letzte gemessene Temperatur */
	bool heating;
	int16_t history[HISTORY_LEN];
	int history_count;
};

extern struct shared_data shared;
extern struct k_mutex shared_lock;
extern struct k_msgq measurement_queue;

/* Startet WLAN-Access-Point und Webserver (web.c) */
void web_start(void);

#endif
