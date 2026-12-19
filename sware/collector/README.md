# Unabhängige Modbus-Messung am Raspberry Pi

`modbus_telemetry.py` liest den Netzzähler über den Modbus-TCP-Endpunkt des
Fronius GEN24 oder Huawei SUN2000. Der Poller läuft unabhängig von der auf dem
ESP32 ausgewählten `EnergySource`. Insbesondere bleibt MQTT als Regelungsquelle
aktiv und der Poller überschreibt `ENERGY_STATE` nicht.

Beispiele nach Installation von `requirements.txt`:

```sh
python3 modbus_telemetry.py fronius_gen24 192.168.1.10 --unit 200 --mqtt-host raspi.local
python3 modbus_telemetry.py huawei 192.168.1.11 --unit 1 --mqtt-host raspi.local
```

Die Meter-Snapshots erscheinen unter `energy/modbus/<vendor>/meter`. Huawei
sendet zusätzlich `energy/modbus/huawei/inverter`. Die Nachrichten enthalten
`sampled_at_utc`, eine Quellenkennung und explizite SI-Einheiten in den
Feldnamen. Positive `grid_power_w` bedeuten Bezug; negative Einspeisung.
Zählerstände sind kumulative Wh. Ausfälle erzeugen keine Nullmessung. Ein
Empfänger muss `sampled_at_utc` auf Alter prüfen; retained MQTT-Nachrichten
sind keine vollständige Historie.

Fronius setzt ein am Netzanschlusspunkt installiertes Smart Meter voraus.
Unterstützt werden die dreiphasigen SunSpec-Meter-Modelle 203 (int+SF) und 213
(float). Das Modell wird entlang der SunSpec-Modellkette gefunden; die Meter-ID
ist konfigurierbar. Bei einem anderen Meter-Modell meldet der Poller einen
Fehler und veröffentlicht keine scheinbar gültigen Daten. PV- und
Batterieleistung von Fronius bleiben im ersten Schritt in der vorhandenen
MQTT-/Solar-API-Telemetrie. Huawei liefert zusätzlich PV-Eingangsleistung,
AC-Gesamtertrag und optionale Batteriedaten. Der AC-Gesamtertrag ist bei einer
Hybridanlage kein reiner PV-Ertragszähler.

Für die spätere Persistenz sollte ein Pi-Datensammler diese MQTT-Themen zusammen
mit den vorhandenen Verbraucher-Themen speichern. Die ESP32-Regelung benutzt
weiterhin ausschließlich ihre konfigurierte aktive Quelle. Eine spätere
Verwendung der Modbus-Werte für Schutz oder Regelung braucht eine explizite
Quellenwahl, Qualitätsprüfung und Frischegrenze pro Messwert.

Die Adressen und Skalen beruhen auf den Fronius-GEN24-SunSpec-Meter-Modellen
und den Huawei-SUN2000-Meter-Registern. Vor Produktivbetrieb sind Meter-Position,
Unit-ID, Vorzeichen und Zählerstände mit den tatsächlich installierten Geräten
zu vergleichen. Ohne angeschlossene Geräte wurden nur Parser-Tests ausgeführt.
