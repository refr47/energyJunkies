# Fronius Smart Meter Zusatzmessung

Im Setup „Fronius Smart Meter per Modbus zusätzlich erfassen“ aktivieren und
die GEN24-IP im Feld „Wechselrichter“ eintragen. Der Dienst arbeitet nur bei
aktiviertem MQTT und wenn der MQTT-Adapter die zentrale EnergySource ist.
Er nutzt Modbus TCP auf Port 502 und liest das dreiphasige Smart Meter mit
Unit ID 200 im SunSpec-Modell 203 (int+SF). Die Modelladresse wird über die
SunSpec-Modellkette ermittelt. Es werden nur Register gelesen.

Alle 60 Sekunden sendet der ESP32 nach einer erfolgreichen Meter-Abfrage
einen nicht-retained MQTT-Datensatz an energy/fronius/telemetry:

    {"ts":1765990000,"import_wh":12345678,"export_wh":3456789,
     "current_a":[4.2,3.1,5.0],"mqtt_mask":31,
     "mqtt":{"grid_w":500,"load_w":-2100,"pv_w":3000,
             "battery_w":-400,"soc_pct":72.5}}

ts ist die UTC-Unixzeit des Modbus-Zyklus oder null, solange die ESP32-Uhr
nicht synchronisiert ist. import_wh und export_wh sind kumulative
Smart-Meter-Zählerstände. current_a enthält die Ströme L1, L2, L3;
ein nicht verfügbarer Phasenstrom wird als null ausgegeben, ohne die
Zählerstände zu verwerfen.
Die MQTT-Werte werden direkt aus dem geschützten Empfangscache kopiert.
Ein Wert, der seit mehr als 120 Sekunden nicht empfangen wurde, wird als
null gesendet. Die Bits von mqtt_mask stehen in dieser Reihenfolge für
grid_w, load_w, pv_w, battery_w, soc_pct.

Die zentrale MQTT-Energiequelle und ihre Regelung bleiben unverändert.
Dieser Dienst schreibt nicht in ENERGY_STATE. MQTT QoS 0 und die kleine
Versandqueue garantieren keine lückenlose Historie; ein Empfänger auf dem
Raspberry Pi muss Nachrichten speichern und fehlende Zeiträume erkennen.
Der separate Pi-Modbus-Poller aus sware/collector/ darf für denselben
GEN24 nicht gleichzeitig betrieben werden.
