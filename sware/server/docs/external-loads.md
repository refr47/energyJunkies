# Externe Verbraucher und EVU-Sperren

## Zuständigkeiten

Der ESP berechnet das verbleibende Viertelstundenbudget aus dem gemessenen
Gesamtnetzbezug. Er begrenzt zuerst die Heizpatrone. Reicht das nicht, soll er
einzelne externe Verbraucher in Prioritätsreihenfolge für eine EVU-Sperre
auswählen. Die Entscheidung hängt vom Budget und vom Netzbezug ab, nicht allein
davon, ob ein Verbraucher gerade einschaltet.

Loxone ist für EVU-Verbraucher der Signalweg zum jeweiligen EVU-Eingang. Die
Wärmepumpe behält ihren eigenen Regler; ein EVU-Signal sperrt oder gibt ihn
frei und ist kein direkter Ein-/Aus-Befehl für den Verdichter. Loxone soll die
physische Mindest-Sperrdauer auch über einen ESP-Neustart hinweg durchsetzen.
Der ESP soll eine Freigabe zusätzlich erst bei ausreichend stabilem Budget
anfordern. Eine angeforderte Freigabe ist noch keine bestätigte Freigabe und
keine Aussage darüber, ob der Verbraucher danach tatsächlich läuft.

## Händische Konfiguration

Die feste Tabelle steht in `src/pid/gridLoads.cpp`. Ein Eintrag hat die Form:

```cpp
{"wp", "Wärmepumpe", 3600, 1, GridLoadControl::EvuBlock, 900,
 MqttTopicId::HeatPumpOn, MqttTopicId::HeatPumpOff,
 MqttTopicId::EvuOn, MqttTopicId::EvuOff},
```

| Feld | Bedeutung |
| --- | --- |
| `id` | Eindeutiger technischer Schlüssel mit höchstens 9 Zeichen; dient später zur Zuordnung von Signal und Rückmeldung. |
| `name` | Anzeigename im GUI. |
| `nominalW` | Geschätzte entlastbare Leistung in Watt. Ein Einzelmesswert ist für das EVU-Modell nicht zwingend; der Gesamtnetzbezug bleibt maßgeblich. |
| `priority` | Kleinere Zahl wird zuerst gesperrt; Wiederfreigabe in umgekehrter Reihenfolge. |
| `control` | `EvuBlock` für einen EVU-Sperreingang; `Switch` und `Adjustable` gehören zum bisherigen Modell. |
| `minBlockSeconds` | Früheste Freigabe nach erfolgreicher Veröffentlichung der Sperre am MQTT-Broker; bei der Wärmepumpe 900 Sekunden. Die physische Verriegelung muss Loxone unabhängig absichern. |
| vier MQTT-Topic-IDs | Meldungen für laufend/stehend und Befehle für Sperre/Freigabe in dieser Reihenfolge. Die Namen stehen zentral in `src/devices/mqttTopics.cpp`. |

`load2` bis `load4` sind noch Platzhalter. Vor ihrer Verwendung müssen ID,
Name, Priorität, Steuerart und eine passende Mindestdauer festgelegt werden.
Die Tabelle hat derzeit vier Plätze; zusätzliche Plätze erfordern eine
Anpassung von `GRID_LOAD_COUNT` und der Tabelle. Im GUI werden die Einträge
angezeigt, aber nicht bearbeitet.

## Zustand eines EVU-Verbrauchers

`GridLoadEvuRuntime` trennt die vom ESP gewünschte Sperre (`blockRequested`)
von der tatsächlich bestätigten Stellung des EVU-Eingangs (`feedback`). Für
letztere gibt es derzeit kein Rückmeldethema; sie bleibt `Unknown`. Der
erfolgreiche MQTT-Publish setzt `blockPublished` und startet `blockedSinceMs`
für die Mindestdauer. Das beweist nur die Annahme durch den Broker, nicht die
Wirkung am EVU-Eingang. Loxone muss die physische Mindest-Sperrdauer auch bei
ESP-Neustart und MQTT-Ausfall gewährleisten. Der Laufzustand der Wärmepumpe
kommt separat von `wp/on` und `wp/off`; eine freigegebene WP kann wegen ihres
eigenen Reglers weiterhin stillstehen.

Für mehrere Verbraucher ist eine Rückmeldung über die tatsächlich wirksame
Sperre sinnvoll. Der ESP kann danach den neuen Gesamtnetzbezug abwarten und
entscheiden, ob ein weiterer Verbraucher gesperrt werden muss. Einzelne
Leistungsmessungen verbessern die Schätzung, sind für dieses Vorgehen aber
keine Voraussetzung.

## MQTT-Verhalten

Loxone meldet `wp/on` mit Payload `1` und `wp/off` mit Payload `0`.
Der ESP sendet `evu/on` mit `1` zum Sperren und `evu/off` mit `0` zur
Freigabe. Die EVU-Befehle sind nicht retained. Nach einem Broker-Reconnect
wird der aktuelle Sollzustand erneut gesendet; alte Befehle bleiben nicht in
der allgemeinen MQTT-Warteschlange. Beim ESP-Neustart wird kein blindes
`evu/off` gesendet. Loxone sollte den aktuellen WP-Zustand nach jedem
Reconnect erneut melden, da der ESP sonst den Laufzustand nicht kennt und
keine neue Sperre auswählen kann.

Der ESP berücksichtigt eine laufende WP anhand ihrer `nominalW` als geschätzte
Entlastung. Nach einer Sperranforderung wartet er eine neue Gesamtnetzmessung
ab, bevor er weitere Verbraucher auswählt. Nach mindestens 900 Sekunden und
einer stabilen Wartezeit von 60 Sekunden wird die WP nur dann freigegeben,
wenn das Viertelstundenbudget ausreichend Reserve auch für ihre geschätzte
Leistung lässt. Bleibt die Messung ungültig, bleibt die Sperranforderung
bestehen. Bei deaktivierter Begrenzung oder Nachtruhe wird nach Ablauf der
Mindestdauer freigegeben. Ein Loxone-Eingang für die physische EVU-Sperre und
dessen eigene Mindestzeit sind für den realen Schutz weiterhin erforderlich.

Für `Switch`-Einträge gilt weiterhin das bisherige JSON-Protokoll auf
`energy/loads/<id>/state` und `energy/loads/<id>/set`. Zusätzliche
EVU-Verbraucher brauchen je eigene MQTT-Topic-IDs im Katalog und passende
Tabelleneinträge.
