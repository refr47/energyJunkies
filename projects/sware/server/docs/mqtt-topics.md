# MQTT-Topic-Katalog

Alle MQTT-Pfade stehen in `src/devices/mqttTopics.cpp`. `include/devices/mqttTopics.h`
definiert ihre `MqttTopicId` und die Metadaten: Richtung, zuständiges Modul,
Payload-Typ, Retain und Versandart. Die fünf Fronius-kompatiblen Loxone-Pfade
können dort weiterhin über die bisherigen `LOXONE_TOPIC_*`-Build-Flags
überschrieben werden.

Module abonnieren `MqttTopicRef`-Einträge. `MqttService` bildet daraus die
Pfade, abonniert sie beim Broker und gibt dem Empfänger beim Eingang die
zugehörige ID zurück. Der Empfänger prüft den Payload-Inhalt. Zum Senden
verwenden Module `mqtt_publish(MqttTopicId, payload)`; Retain und die
Warteschlangenregel kommen aus dem Katalog.

`LoadState` und `LoadSet` sind Vorlagen für `energy/loads/<id>/state` und
`energy/loads/<id>/set`. Die konkrete ID kommt aus `GridLoadConfig` und wird
beim Abonnieren bzw. Senden als `instance` übergeben. Für spezielle
EVU-Verbraucher werden neue feste Topic-IDs im Katalog angelegt und im
jeweiligen `GridLoadConfig`-Eintrag referenziert.

EVU-Befehle (`EvuSnapshot`) werden direkt aus dem aktuellen Sollzustand
gesendet und nicht in die allgemeine Warteschlange gelegt. Heizungswerte
(`HeatingSnapshot`) sind retained und werden nach Broker-Reconnect als
aktueller Snapshot neu gesendet. `LoadCommand` hat eine maximale
Warteschlangenzeit von 10 Sekunden und wird vor dem Senden gegen den
aktuellen Verbraucherzustand geprüft. Die 15-Minuten-Sperrdauer der
Wärmepumpe bleibt eine Regel in `GridLoadController` und Loxone.
