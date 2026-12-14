# Heizplan, Notfallgrenze und lokaler Viertelstundenverlauf

Der optionale Tagesplan ist standardmäßig ausgeschaltet. Neue Einstellungen
verwenden 10:00 bis 16:00 Uhr als frei veränderbaren Vorschlagswert. In diesem Zustand bleibt
`heizstab_temp_min` die sofort wirksame Mindesttemperatur. Bei eingeschaltetem
Plan ist dieser Wert die Zieltemperatur des Tarifintervalls. Die separate
`heating_plan_emergency_c` gilt jederzeit, auch außerhalb des Intervalls und
bei ungültiger Uhrzeit. Sie muss unter der Zieltemperatur liegen. Sensorfehler
und die absolute Temperaturgrenze schalten weiterhin alle Heizpfade ab.

Die lokalen Minuten `heating_plan_start_minute` und `heating_plan_end_minute`
liegen zwischen 0 und 1439; ein Fenster darf über Mitternacht reichen. Gleiche
Zeiten werden bei aktivem Plan abgelehnt. Uhrzeit und Sommerzeit folgen der am
ESP eingestellten lokalen Zeitzone. Alte Schema-2-NVS-Snapshots erhalten beim
Lesen einen ausgeschalteten Heizplan; bestehendes Heizverhalten bleibt erhalten.

`heating_plan_boiler_liters` ist das geschätzte wirksame Wasservolumen. Die
Planung schätzt den Wärmebedarf als `Liter × (Zieltemperatur − Temperatur) ×
1,163 Wh` und die Heizdauer mit 20 % Zeitreserve aus der konfigurierten
Heizleistung. Das ist keine Zusage: Wasserschichtung, Sensorposition,
Wärmeverluste und Leistungsbegrenzung können die Dauer verändern.
Bei aktivierter gleichmäßiger Verteilung wird die fehlende Energie mit 20 %
Reserve auf die Restzeit des Fensters aufgeteilt und die angeforderte Leistung
bei jeder Temperaturänderung neu berechnet. `heating_plan_max_power_w` begrenzt
diese Leistung; 0 verwendet die konfigurierte Heizstableistung. Kann die
Restenergie wegen Leistungs- oder Netzbezugslimit nicht mehr geliefert werden,
ist die Zieltemperatur bis Fensterende nicht garantiert. Bei ausgeschalteter
Verteilung bleibt der bisherige späteste Start erhalten. PV-Überschussautomatik,
Legionellenprogramm und manuelles Heizen bleiben eigenständige Betriebsarten.
Der Zeitraum ist nur ein Näherungswert für EEG-Strom, solange keine EEG-Daten
vorliegen.

Das Legionellenintervall ist in Stunden. Der letzte erreichte Zielwert wird
mit synchronisierter Uhrzeit im NVS gespeichert. Der nächste Fälligkeitstermin
ist dieser Zeitpunkt plus Intervall. Aus Boilerinhalt, Temperaturdifferenz und
Heizstableistung wird die erforderliche Startzeit mit 20 % Reserve geschätzt.
Wenn ein Tagesfenster vor der Fälligkeit genügend Zeit bietet, wird sein
spätester passender Start gewählt. Sonst beginnt der eigenständige Zyklus zum
berechneten Start auch außerhalb des Fensters. Bei ausgeschaltetem Tagesplan
gilt derselbe Fälligkeitstermin ohne bevorzugtes Fenster. Ein begonnener Zyklus
läuft bis zum Zielwert weiter. Absolute Temperatur- und Netzbezugsgrenzen bleiben aktiv;
sie können den Zyklus blockieren. Ohne synchronisierte Uhr läuft die bisherige
`millis()`-Planung als Rückfall. Eine Haltezeit am Zielwert ist derzeit nicht
konfigurierbar.

Während des gesamten aktiven Tarifintervalls läuft die Energieabfrage im
Normalintervall, auch wenn die nächtliche Abfragepause konfiguriert ist. Bei
Unterschreiten der Notfallgrenze außerhalb des Intervalls wird ebenfalls
weiter gemessen, sofern die Viertelstundenbegrenzung aktiviert ist. Für alle
Heizarten gilt dieselbe Leistungsgrenze. Ohne frische Netzmessung ist ihre
sichere Berechnung unmöglich; bei eingeschalteter Begrenzung bleibt die
Heizleistung deshalb null, auch im Notfall. Die GUI zeigt diesen Zustand an.

Die Vue-Seiten `/heizplan`, `/netzbezug` und `/netzbezug/verlauf` trennen
Einstellungen, Livewerte und Historie. `/netzbezug/verlauf` verwendet die
bestehende Dexie-IndexedDB im jeweiligen Browser. Abgeschlossene Intervalle
werden anhand ihres UTC-Starts dedupliziert und mit Messabdeckung,
Vollständigkeit, Bezug und damaligem Limit gespeichert. Ein Durchschnitt wird
nur bei vollständigen Messungen angezeigt. CSV-Export und Löschen sind lokal.
Der Lösch-Cursor bleibt erhalten, damit der zuletzt wiederholt gesendete
WebSocket-Wert nicht sofort erneut erscheint. Der ESP liefert aktuell nur das
letzte abgeschlossene Intervall: Wenn der Browser geschlossen oder die
Anwendung nicht angemeldet ist, fehlen ältere Intervalle dauerhaft in dieser
lokalen Historie. Es handelt sich um
Schätzwerte, nicht um abrechnungsfähige Zählerdaten.
