# MQTT-Energiedaten in SQLite sammeln

Dieses eigenständige Werkzeug läuft auf dem Raspberry Pi. Es verändert die
ESP32-Regelung nicht und braucht selbst keine Modbus-Verbindung.


Die Python-Skripte im tools-Verzeichnis gehören zum SQLite-Datenweg:

| Skript | Aufgabe | Dauerhaft starten? |
|---|---|---|
| energy_collector.py | Empfängt Energie- und Prognosedaten über MQTT und speichert sie in SQLite. | Ja, für neue Daten. |
| energy_api.py | Liest SQLite und liefert Bilanz und PV-Prognose an die Vue-Seite. | Ja, für diese beiden GUI-Tabs. |
| energy_query.py | Fragt historische Daten für Auswertung und späteres KI-Training ab. | Nein, nur bei Bedarf. |

a) Influx: Auf dem Raspi muss die InfluxDB laufen und vom ESP32 erreichbar sein. Das ESP32-Setup-Häkchen aktiviert dessen eigenen Schreib-Task. Kein Python-Skript aus tools ist für Influx nötig. Die Visualisierung erfolgt über InfluxDB oder optional Grafana.

b) GUI: Die normale Live-GUI läuft über den ESP32 und benötigt keinen Python-Dienst. Für die Tabs Bilanz und PV-Prognose müssen zusätzlich der MQTT-Broker, energy_collector.py und energy_api.py laufen. Der Collector legt die SQLite-Datei an; danach kann die API mit derselben Datei gestartet werden. Im GUI muss die Pi-API-Adresse erreichbar sein.

```sh
python3 -m pip install -r requirements-energy-collector.txt
python3 energy_collector.py --host raspi.local --db /pfad/zu/energy.sqlite3
```

--host: Host des mqtt servers
--user, --password: authori für benutzung

Optional: `--port`, `--user`, `--password`, `--max-age` (Standard 120 Sekunden)
und `--heartbeat` (Standard 900 Sekunden). Die fünf numerischen Fronius-Topics
werden einzeln abonniert; zusätzlich werden `energy/fronius/telemetry` und
`energy/weather/forecast` abonniert.
Falls die Topic-Pfade im ESP32-Build überschrieben wurden, müssen sie im
Skript entsprechend angepasst werden.

`fronius_values` enthält den Eingangswert jeder Änderung und einen
Kontrollwert mindestens alle 15 Minuten, sofern der Sender weiter publiziert.
`meter_snapshots` enthält jeden empfangenen Meter-Datensatz samt den zum
Empfangszeitpunkt frischen Fronius-Werten. Ein noch nie empfangener oder zu
alter Wert bleibt SQL `NULL`; ein empfangener Wert `0` bleibt `0`.
Die Herkunft der kopierten Werte ist über die Spalten `*_received_at_ms`
nachvollziehbar. Die im ESP32-Payload enthaltene `mqtt`-Kopie wird bewusst
nicht als eigenständige Quelle gespeichert. Retained MQTT-Nachrichten werden
ignoriert, da sie keinen verlässlichen ursprünglichen Messzeitpunkt besitzen.
Die ESP32-Uhrzeit wird getrennt als `device_ts_s` aufbewahrt; für die
Eingangsreihenfolge zählt die Pi-Zeit `received_at_ms` (UTC, Millisekunden).

`forecast_runs` enthält die Ausgabezeit und den Empfangsstatus einer
Wetterprognose. `forecast_hours` enthält die 24 stündlichen Werte der Ausgabe:
Intervallende, Einstrahlung, Bewölkung, Temperatur und prognostizierte
PV-Leistung. Vier MQTT-Teile bilden eine Ausgabe. Eine unvollständige Ausgabe
bleibt gespeichert, wird aber von der Abfrage nicht als gültige Prognose
verwendet. Erneute Ausgaben für dieselbe Zielstunde bleiben als eigene
Versionen erhalten.

Zählerstände werden bei jedem empfangenen Meter-Datensatz gespeichert, auch
wenn sie sich nicht geändert haben. Fehlerhafte Nachrichten werden geloggt und
nicht gespeichert. Ein Ausfall des Meters verhindert nicht die unabhängige
Speicherung der Fronius-Einzelwerte. Es gibt keine automatische Löschung oder
harte Datenbankgröße: Bis eine Abfrage und Archivierung festgelegt sind,
bleibt die vollständige Historie erhalten. Speicherplatz und SQLite-WAL-Datei
sollten auf dem Pi überwacht werden; die Datenbank gehört auf ein lokales
Dateisystem und sollte regelmäßig gesichert werden.

Vorzeichen der Akku- und Netzleistung entsprechen unverändert den jeweiligen
Fronius-MQTT-Payloads. Eine Umrechnung in Lade- und Entladeleistung sollte erst
nach Prüfung der tatsächlichen Senderkonvention erfolgen.




## Historische Abfrage

Die Abfrage ist eigenständig und öffnet die SQLite-Datei schreibgeschützt:

```sh
python3 energy_query.py --db /pfad/zu/energy.sqlite3 state --at 2026-12-19T14:00:00+01:00
python3 energy_query.py --db /pfad/zu/energy.sqlite3 series --from 2026-12-19T00:00:00+01:00 --to 2026-12-20T00:00:00+01:00 --step-minutes 15
```

`state` liefert ein JSON-Objekt, `series` ein JSON-Objekt pro Zeile. `--at`
und `--from` sind inklusive, `--to` exklusiv. Zeitangaben müssen eine Zeitzone
enthalten; die interne Ausgabe verwendet UTC-Millisekunden. Die Abfrage wählt
nur den letzten bereits empfangenen Meter-Snapshot. Meter und Einzelwerte
erhalten jeweils `valid`, `age_ms` und den Empfangszeitpunkt. Ein Wert älter
als `--max-age` (Standard 120 Sekunden) wird als `null` ausgegeben. Ein
unbekannter Wert wird nicht zu 0 und eine Lücke nicht unbegrenzt fortgeschrieben.
`state` liefert auch die zu diesem Zeitpunkt bereits vollständig empfangene
Wetterprognose mit ihren zukünftigen Stundeneinträgen. `series` liefert zur
Vermeidung wiederholter Daten die Ausgabezeit und nur die nächste Stunde;
die volle Stundenreihe kann über `state` für denselben Zeitpunkt gelesen werden.

Die regelmäßige Reihe ist eine Vorbereitung für spätere Trainingsdaten. Sie
enthält noch keine Preise, Schaltentscheidungen oder Zielwerte.
Diese müssen mit ihrem damaligen Verfügbarkeitszeitpunkt ergänzt werden; sonst
könnten zukünftige Informationen in historische Eingaben gelangen. Auch nach
einem Training löscht die Abfrage keine Daten.

Da die Abfrage den zuletzt gespeicherten Meter-Snapshot verwendet, erscheinen
Fronius-Einzelwerte erst mit dem nächsten Meter-Datensatz in `state` oder
`series`. Fällt der Meter-Dienst aus, wird der Zustand nach Ablauf von
`--max-age` ungültig, obwohl einzelne Fronius-Topics weiter gespeichert werden.
Für eine spätere Live-Optimierung wäre daher ein gesonderter aktueller Zustand
aus dem laufenden MQTT-Empfang sinnvoll; die historische Abfrage bleibt
zeitlich reproduzierbar.

## Lesende API für die Energie-Seite

Die Vue-Seite „Energie“ lädt Tages-, Monats- und Jahresbilanzen sowie die
stündliche PV-Prognose über einen kleinen HTTP-Dienst auf dem Raspberry Pi.
Der Dienst liest SQLite schreibgeschützt und verwendet keine zusätzliche
Python-Bibliothek:

```sh
python3 energy_api.py --db /pfad/zu/energy.sqlite3 \
  --bind 0.0.0.0 --port 8765 --allow-origin http://esp32.local
```

`--allow-origin` muss genau der Browser-Adresse des ESP32 entsprechen,
einschließlich eines gegebenenfalls verwendeten Ports. Standardmäßig bindet
der Dienst nur an `127.0.0.1`; für Zugriff vom Browser im LAN ist `--bind`
wie oben nötig. Auf der Energie-Seite kann die Pi-Adresse eingetragen werden,
zum Beispiel `http://raspi.local:8765`. Sie wird nur im Browser gespeichert.
Falls keine Adresse gespeichert wurde, versucht der Client den im Setup
eingetragenen MQTT-Host mit Port 8765.

`GET /api/v1/energy/overview?period=day|month|year` liefert Bilanz, letzte
vollständige Prognose und Alter der einzelnen Messwertgruppen. Zählerdifferenzen
werden nur zwischen plausibel aufeinanderfolgenden Messungen verwendet;
PV- und Hausenergie sind Integrale der Leistungswerte und damit Schätzungen.
Die API kennzeichnet Lücken durch `coverage`; Quoten bleiben bei weniger als
95 % Abdeckung `null`. Die Eigenverbrauchsquote setzt voraus, dass keine aus
dem Netz geladene Batterieenergie eingespeist wird. Der Dienst bietet derzeit
keine Benutzeranmeldung; nur im vertrauten lokalen Netz betreiben.
