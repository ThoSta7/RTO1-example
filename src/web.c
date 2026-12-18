/*
 * Teil 2: Sende-Thread + Webserver
 * - Sende-Thread: holt Messungen aus der Message Queue und legt den Verlauf an
 * - Webserver: zeigt Temperatur + Verlauf und nimmt neue Schwellwerte an
 *
 * Der ESP32 macht ein eigenes WLAN auf (kein Router noetig):
 *   SSID "Zephyr-Heizung", Passwort "zephyr1234", Seite: http://192.168.4.1
 */
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <stdio.h>
#include <string.h>
#include "shared.h"

#define AP_SSID "Zephyr-Heizung"
#define AP_PSK  "zephyr1234"
#define AP_IP   "192.168.4.1"

/* ---- Sende-Thread: Message Queue -> Verlauf ---- */

static void send_thread(void)
{
	struct measurement m;

	while (1) {
		/* Blockiert, bis der Regel-Thread eine Messung schickt */
		k_msgq_get(&measurement_queue, &m, K_FOREVER);

		k_mutex_lock(&shared_lock, K_FOREVER);
		shared.temp = m.temp;
		shared.heating = m.heating;
		if (shared.history_count == HISTORY_LEN) {
			/* Verlauf voll: aeltesten Wert vorne entfernen */
			memmove(&shared.history[0], &shared.history[1],
				(HISTORY_LEN - 1) * sizeof(shared.history[0]));
			shared.history_count--;
		}
		shared.history[shared.history_count++] = m.temp;
		k_mutex_unlock(&shared_lock);
	}
}

/* Prioritaet 7: unwichtiger als der Regel-Thread (5) */
K_THREAD_DEFINE(send_tid, 2048, send_thread, NULL, NULL, NULL, 7, 0, 0);

/* ---- Webserver ---- */

static uint16_t http_port = 80;
HTTP_SERVICE_DEFINE(web_service, NULL, &http_port, 2, 2, NULL, NULL, NULL);

/* GET /  ->  die Webseite (src/index.html, beim Bauen gzip-gepackt) */
static const uint8_t index_html_gz[] = {
#include "index.html.gz.inc"
};

static struct http_resource_detail_static index_detail = {
	.common = {
		.type = HTTP_RESOURCE_TYPE_STATIC,
		.bitmask_of_supported_http_methods = BIT(HTTP_GET),
		.content_encoding = "gzip",
		.content_type = "text/html",
	},
	.static_data = index_html_gz,
	.static_data_len = sizeof(index_html_gz),
};
HTTP_RESOURCE_DEFINE(index_res, web_service, "/", &index_detail);

/* GET /data  ->  aktuelle Werte als JSON, z.B.
 * {"temp":235,"lower":200,"upper":250,"heating":0,"history":[231,233,235]}
 */
static int data_handler(struct http_client_ctx *client, enum http_transaction_status status,
			const struct http_request_ctx *request_ctx,
			struct http_response_ctx *response_ctx, void *user_data)
{
	static char buf[1024];
	int len;

	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0; /* erst antworten, wenn die Anfrage komplett da ist */
	}

	k_mutex_lock(&shared_lock, K_FOREVER);
	len = snprintf(buf, sizeof(buf),
		       "{\"temp\":%d,\"lower\":%d,\"upper\":%d,\"heating\":%d,\"history\":[",
		       shared.temp, shared.lower, shared.upper, shared.heating);
	for (int i = 0; i < shared.history_count; i++) {
		len += snprintf(buf + len, sizeof(buf) - len, "%s%d",
				i > 0 ? "," : "", shared.history[i]);
	}
	k_mutex_unlock(&shared_lock);
	len += snprintf(buf + len, sizeof(buf) - len, "]}");

	response_ctx->body = (const uint8_t *)buf;
	response_ctx->body_len = len;
	response_ctx->final_chunk = true;
	return 0;
}

static struct http_resource_detail_dynamic data_detail = {
	.common = {
		.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		.bitmask_of_supported_http_methods = BIT(HTTP_GET),
		.content_type = "application/json",
	},
	.cb = data_handler,
};
HTTP_RESOURCE_DEFINE(data_res, web_service, "/data", &data_detail);

/* POST /set  mit Inhalt "lower=200&upper=250"  ->  neue Schwellwerte */
static int set_handler(struct http_client_ctx *client, enum http_transaction_status status,
		       const struct http_request_ctx *request_ctx,
		       struct http_response_ctx *response_ctx, void *user_data)
{
	static char body[32];
	static size_t body_len;
	int lower, upper;

	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		body_len = 0;
		return 0;
	}

	/* Der Inhalt kann in mehreren Stuecken ankommen: sammeln */
	if (body_len + request_ctx->data_len >= sizeof(body)) {
		body_len = 0;
		return -ENOMEM;
	}
	memcpy(body + body_len, request_ctx->data, request_ctx->data_len);
	body_len += request_ctx->data_len;

	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	body[body_len] = '\0';
	body_len = 0;

	const char *answer;

	if (sscanf(body, "lower=%d&upper=%d", &lower, &upper) == 2 && lower < upper) {
		k_mutex_lock(&shared_lock, K_FOREVER);
		shared.lower = lower;
		shared.upper = upper;
		k_mutex_unlock(&shared_lock);
		printk("Neue Schwellwerte: %d .. %d (0,1 C)\n", lower, upper);
		answer = "OK";
	} else {
		response_ctx->status = HTTP_400_BAD_REQUEST;
		answer = "Fehler: unterer Wert muss kleiner als oberer sein";
	}
	response_ctx->body = (const uint8_t *)answer;
	response_ctx->body_len = strlen(answer);
	response_ctx->final_chunk = true;
	return 0;
}

static struct http_resource_detail_dynamic set_detail = {
	.common = {
		.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		.bitmask_of_supported_http_methods = BIT(HTTP_POST),
	},
	.cb = set_handler,
};
HTTP_RESOURCE_DEFINE(set_res, web_service, "/set", &set_detail);

/* ---- WLAN-Access-Point + DHCP + HTTP-Server starten ---- */

void web_start(void)
{
	struct net_if *iface = net_if_get_default();
	struct net_in_addr addr, mask, pool;

	/* Feste IP 192.168.4.1 fuer den ESP32 */
	net_addr_pton(NET_AF_INET, AP_IP, &addr);
	net_addr_pton(NET_AF_INET, "255.255.255.0", &mask);
	net_if_ipv4_addr_add(iface, &addr, NET_ADDR_MANUAL, 0);
	net_if_ipv4_set_netmask_by_addr(iface, &addr, &mask);

	/* DHCP-Server: verteilt Adressen ab 192.168.4.10 an Handy/Laptop */
	pool = addr;
	pool.s4_addr[3] = 10;
	net_dhcpv4_server_start(iface, &pool);

	/* WLAN-Access-Point einschalten */
	struct wifi_connect_req_params ap = {
		.ssid = (const uint8_t *)AP_SSID,
		.ssid_length = strlen(AP_SSID),
		.psk = (const uint8_t *)AP_PSK,
		.psk_length = strlen(AP_PSK),
		.security = WIFI_SECURITY_TYPE_PSK,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
		.channel = WIFI_CHANNEL_ANY,
	};

	if (net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, iface, &ap, sizeof(ap)) != 0) {
		printk("WLAN-AP konnte nicht gestartet werden\n");
		return;
	}

	http_server_start();
	printk("WLAN \"%s\" (Passwort %s), Webseite: http://%s\n", AP_SSID, AP_PSK, AP_IP);
}
