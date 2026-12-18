// One-Pager: Zephyr RTOS – Kernel & Kommunikation
// Uebersetzen: typst compile Stadler_Zephyr.typ

#set document(title: "Zephyr RTOS: Kernel & Kommunikation", author: "Thomas Stadler")
#set page(paper: "a4", margin: (x: 1.3cm, top: 1.0cm, bottom: 0.9cm))
#set text(font: "New Computer Modern", size: 9.5pt, lang: "de")
#set par(justify: true, leading: 0.5em, spacing: 0.6em)
#set list(spacing: 0.45em, indent: 0.2em)
#set heading(numbering: "1")
#show heading: set text(size: 10.5pt)
#show heading: set block(above: 0.9em, below: 0.5em)
#show raw: set text(font: "DejaVu Sans Mono", size: 7.5pt)
#set table(stroke: 0.4pt + luma(170), inset: 3.5pt)
#show table: set text(size: 8.5pt)
#show table: set par(justify: false)

// ---------- Kopf ----------
#align(center)[
  #text(size: 15pt, weight: "bold")[Zephyr RTOS: Threads & Kommunikation] \
  
]

// ---------- Hilfsfunktionen fuer die Skizze ----------
#let box-at(x, y, w, h, title, sub, fill: luma(245)) = place(dx: x * 1cm, dy: y * 1cm,
  rect(width: w * 1cm, height: h * 1cm, radius: 3pt, fill: fill, stroke: 0.6pt,
    align(center + horizon, text(size: 8pt)[*#title* \ #text(size: 7pt, sub)])))

#let arrow(x1, y1, x2, y2, label: none, dx: 0, dy: -0.28, both: false) = {
  let (a, b) = ((x1 * 1cm, y1 * 1cm), (x2 * 1cm, y2 * 1cm))
  place(line(start: a, end: b, stroke: 0.8pt))
  let head(p, q) = {
    // Pfeilspitze bei q, zeigt von p nach q
    let (vx, vy) = (q.at(0) - p.at(0), q.at(1) - p.at(1))
    let l = calc.sqrt(vx / 1cm * vx / 1cm + vy / 1cm * vy / 1cm) * 1cm
    let (ux, uy) = (vx / l * 0.18cm, vy / l * 0.18cm)
    place(polygon(fill: black, stroke: none, q,
      (q.at(0) - ux - uy * 0.5, q.at(1) - uy + ux * 0.5),
      (q.at(0) - ux + uy * 0.5, q.at(1) - uy - ux * 0.5)))
  }
  head(a, b)
  if both { head(b, a) }
  if label != none {
    place(dx: ((x1 + x2) / 2 + dx) * 1cm - 2cm, dy: ((y1 + y2) / 2 + dy) * 1cm - 0.15cm,
      box(width: 4cm, align(center, text(size: 7pt, label))))
  }
}

#v(0.3em)
#columns(2, gutter: 0.6cm)[

= Der Zephyr-Kernel
- Herzstück jeder Zephyr-Anwendung: verteilt die CPU auf *Threads*, bietet Synchronisation und Datenaustausch. Treiber und Netzwerk nutzen dieselben Dienste [1]
- Skaliert von ca. 2 KB RAM (Sensor) bis 50–900 KB mit WLAN/BLE (Smartwatch, Gateway) [1]
- *Alles zur Build-Zeit*: Nur benötigte Dienste werden eingebaut, Kernel-Objekte entstehen statisch per `K_…_DEFINE`, ohne `malloc` [2]

= Threads und Scheduling
```c
K_THREAD_DEFINE(name, stack_size, fn,
                p1, p2, p3, prio, options, delay);
```
#table(columns: (auto, auto, 1fr),
  table.header([*Ebene*], [*Art*], [*Verhalten*]),
  [ISR], [Interrupt], [unterbricht jeden Thread],
  [Prio < 0], [kooperativ], [läuft, bis er selbst wartet oder `k_yield()` aufruft],
  [Prio ≥ 0], [präemptiv], [wird verdrängt, sobald ein wichtigerer Thread bereit ist],
)
- `delay` = 0: startet beim Booten automatisch, vor `main()`. `main()` ist selbst nur ein Thread (Prio 0), nach `return` laufen die anderen weiter
- Kein Rückgabewert: Ergebnisse über `p1`–`p3` (Zeiger) oder IPC weitergeben
#colbreak()
- Es läuft immer der *bereite* Thread mit der *höchsten Priorität* (kleinere Zahl = wichtiger), bei Gleichstand der am längsten wartende. Optional Time Slicing [3, 4]
- Neu entschieden wird, wenn ein Thread wartet (`k_sleep`, `k_sem_take`), einer bereit wird (`k_sem_give`) oder eine ISR endet [4]
- *Echtzeit*: feste Prioritäten, wartende Threads kosten keine CPU. Zeitkritisches bekommt die kleinste Zahl, ISRs bleiben kurz und wecken einen Thread [4, 5]

*Wichtige Thread-Funktionen* [3]
#[
#show raw: set text(size: 6.8pt)
#table(columns: (auto, 1fr),
  table.header([*Funktion*], [*Wirkung*]),
  [`k_thread_create(…)`], [`K_THREAD_DEFINE` zur Laufzeit],
  [`k_thread_start(tid)`], [startet Thread],
  [`k_sleep(t)`, `k_msleep(ms)`], [schlafen, CPU frei für andere],
  [`k_yield()`], [CPU an gleiche Prio abgeben],
  [`k_thread_join(tid, t)`], [warten, bis ein Thread endet],
  [`k_thread_suspend/resume(tid)`], [anhalten / weiterlaufen lassen],
  [`k_thread_abort(tid)`], [Thread sofort beenden],
  [`k_thread_priority_set(tid, p)`], [Priorität zur Laufzeit ändern],
)
]
]

= Synchronisation und IPC
#[
#show raw: set text(size: 6.8pt)
#table(columns: (auto, auto, auto, auto, 1fr),
  table.header([*Objekt*], [*Anlegen*], [*Benutzen*], [*aus ISR*], [*Wofür?*]),
  [Semaphore], [`K_SEM_DEFINE(s, start, max)`], [`k_sem_give(&s)` \ `k_sem_take(&s, t)`], [geben], [Ereignis melden, Thread wecken],
  [Mutex], [`K_MUTEX_DEFINE(m)`], [`k_mutex_lock(&m, t)` \ `k_mutex_unlock(&m)`], [nein], [gemeinsame Daten schützen, mit Prioritätsvererbung],
  [Message Queue], [`K_MSGQ_DEFINE(q, size, n, align)`], [`k_msgq_put(&q, &d, t)` \ `k_msgq_get(&q, &d, t)`], [ja\*], [Daten kopieren: Erzeuger → Verbraucher],
  [Timer], [`K_TIMER_DEFINE(tm, fn, NULL)`], [`k_timer_start(&tm, start, periode)`], [`fn` = ISR], [periodischer Takt (+ Semaphore)],
  [Event], [`K_EVENT_DEFINE(e)`], [`k_event_post(&e, bits)` \ `k_event_wait(&e, bits, …, t)`], [posten], [auf mehrere Ereignisse warten],
  [Workqueue], [`K_WORK_DEFINE(w, fn)`], [`k_work_submit(&w)`], [ja], [Arbeit aus ISR auslagern],
)
]
#v(-0.3em)
#text(size: 8.5pt)[
*Timeout `t`:* `K_NO_WAIT` (sofort zurück), `K_MSEC(n)`, `K_FOREVER` (warten bis verfügbar). \*Eine ISR darf nie warten, also nur `K_NO_WAIT` [5, 6] und nie einen Mutex benutzen, weil ein Mutex einem Thread gehört (Mutex würde unterbrochenem Thread gehören).\
*Faustregel:* Signal → Semaphore · gemeinsame Variable → Mutex · Daten weiterreichen → Message Queue [1, 6]
]

#columns(2, gutter: 0.6cm)[
= Praxis: Thermostat mit Webserver
Ein ESP32-DevKitC regelt eine Heizplatte: Ein DS18B20 misst die Temperatur. Fällt sie unter den *unteren Schwellwert*, schaltet die Heizplatte ein (Demo: LED), bis der *obere Schwellwert* erreicht ist. Der ESP32 öffnet ein eigenes WLAN mit einer Webseite. Sie zeigt Temperatur und Verlauf, dort werden die Schwellwerte eingestellt. Alles läuft auf einem Kern aufgeteilt auf 2 Threads.

#colbreak()
- *Regel-Thread* (Prio 5): alle 2 s per Timer + Semaphore geweckt, misst, schaltet, sendet den Messwert per `k_msgq_put(…, K_NO_WAIT)`, wartet also nie
- *Sende-Thread* (Prio 7): holt Messwerte mit `K_FOREVER` ab und füllt den Verlauf
- *HTTP-Server* von Zephyr [7]: Werte an den Browser, neue Schwellwerte zurück. Ein Mutex schützt die gemeinsamen Daten
]

#figure(
  kind: image,
  supplement: [Abb.],
  box(width: 17.6cm, height: 3.55cm, {
    show raw: set text(size: 6.5pt)
    let hl = rgb("#fde7e7")
    box-at(0, 0, 2.9, 1.2, [Timer (ISR)], [`K_TIMER_DEFINE` \ alle 2 s])
    box-at(4.6, 0, 3.6, 1.2, [Regel-Thread], [Prio 5, präemptiv \ messen + schalten], fill: hl)
    box-at(10.8, 0, 3.6, 1.2, [Sende-Thread], [Prio 7, präemptiv \ Verlauf füllen])
    box-at(0, 2.3, 2.9, 1.2, [DS18B20 + LED], [Sensor-API, GPIO])
    box-at(6.6, 2.3, 4.0, 1.2, [`shared` + `k_mutex`], [Schwellwerte, Temperatur, \ Verlauf])
    box-at(12.0, 2.3, 3.0, 1.2, [HTTP-Server], [Zephyr, Prio −1, \ kooperativ])
    box-at(15.8, 2.3, 1.8, 1.2, [Browser], [])

    arrow(2.9, 0.6, 4.6, 0.6, label: [`k_sem_give`])
    arrow(8.2, 0.6, 10.8, 0.6, label: [`k_msgq` (Messwert)])
    arrow(2.9, 2.6, 5.1, 1.2, label: [lesen / schalten], dx: -1.3, dy: 0.0, both: true)
    arrow(7.4, 2.3, 7.0, 1.2, label: [liest Schwellwerte], dx: -1.2, dy: 0.05)
    arrow(11.6, 1.2, 10.2, 2.3, label: [schreibt Verlauf], dx: 1.45, dy: 0.05)
    arrow(10.6, 2.9, 12.0, 2.9, both: true)
    arrow(15.0, 2.9, 15.8, 2.9, both: true)
  }),
  caption: [Threads und Kernel-Objekte des Thermostats (eigene Grafik). Rot: zeitkritischer Thread.],
)

= Fazit
*Stärken:* einheitliche Kernel-API mit gleichem Timeout-Prinzip, statische Objekte, Treiber und Netzwerk auf demselben Kernel. *Schwächen:* viele Stellschrauben (Stack-, Puffergrößen, Prioritäten), Treiber-Einschränkungen durch vorgefertigte Treiber. *Lohnt sich* bei mehreren nebenläufigen Aufgaben mit Echtzeit und Konnektivität. Für eine einzelne einfache Aufgabe genügt eine Hauptschleife.

#text(size: 7pt)[
#set par(spacing: 0.35em, justify: false)
#show raw: set text(size: 6pt)
*Quellen* (Zephyr-Doku, abgerufen am 18.12.2026, `D` = https://docs.zephyrproject.org/latest/kernel/services): #h(0.3em)
[1] Kernel Services: `D/index.html` ·
[2] Introduction: `…/latest/introduction/index.html` ·
[3] Threads: `D/threads/index.html` ·
[4] Scheduling: `D/scheduling/index.html` ·
[5] Interrupts: `D/interrupts.html` ·
[6] `D/synchronization/` (Semaphores, Mutexes, Events), `D/data_passing/message_queues.html`, `D/threads/workqueue.html` ·
[7] HTTP Server: `…/latest/services/connectivity/networking/api/http_server.html` ·
Projekt: github.com/ThoSta7/RTO1-example (Branch `thomas`)
]
