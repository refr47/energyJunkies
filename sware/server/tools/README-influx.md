# InfluxDB-Ausgabe des ESP32

`FEATURE_INFLUX=1` in `platformio.ini` baut den optionalen Influx-Schreibdienst
ein. Das Häkchen „Influx aktivieren“ im Setup schaltet ihn zur Laufzeit ein und
aus; der ESP32 startet keinen Dienst auf dem Influx-Server. Mit
`FEATURE_INFLUX=0` oder ohne dieses Define enthält die Firmware keinen
Influx-Schreibcode. SQLite auf dem Raspberry Pi ist davon unabhängig.

Der Influx-Task schreibt über die bereits eingestellte URL, Organisation,
Bucket und das Token. Alle Netzwerkzugriffe laufen in diesem Task und nicht
in der Energie- oder Fronius-Task. Ein Serverausfall unterbricht daher keine
Messung oder Regelung; während des Ausfalls werden keine Daten nachgeholt.

| Measurement | Felder | Herkunft / Takt |
| --- | --- | --- |
| `energy` | `valid`, `sampleAgeMs`, `gridPowerW`, `loadPowerW`, `pvPowerW`, optional `batteryPowerW`, `batterySocPct` | Aktive Energiequelle, bei neuen Messungen; `source`-Tag |
| `boiler` | `temperatureValid`, `temperature1C`, `temperature2C`, `heaterPowerW`, `heaterBudgetW`, `relayL1`, `relayL2`, `pwm` | Laufender ESP32-Zustand, etwa alle 20 s |
| `smart_meter` | `importWh`, `exportWh`, `currentL1A`, `currentL2A`, `currentL3A`, `currentMaxA`, `currentSpreadA` | Fronius Smart Meter, einmal je erfolgreichem Modbus-Poll (normalerweise alle 60 s) |
| `pv_forecast` | `valid`, bei gültiger Prognose `todayWh`, `remainingTodayWh`, `tomorrowWh`, `dayAfterTomorrowWh` | ESP32-Prognosezustand, etwa jede Minute |
| `pv_forecast_hour` | `pvPowerW`, `irradiationWm2`, `cloudPct`, `temperatureC`, `issuedAtS` | 24 Stunden der letzten Wetterprognose; Zeitstempel ist das Ende der Zielstunde |

Ein fehlender oder veralteter Messwert wird ausgelassen, nicht als Null
geschrieben. Ein empfangener Nullwert bleibt Null. Die drei Phasenströme und
die daraus berechnete Spreizung sind nur bei aktivem Fronius-Modbus-Dienst
verfügbar; die Spreizung erfordert alle drei gültigen Ströme. Sie dient der
Beobachtung, nicht der automatischen Schaltung. Die Zählerstände sind absolute
Wh-Werte; für Tagesenergie sind gültige Zählerdifferenzen zu bilden.
Beim AMIS Reader wird nur die Netzleistung aus `energy` geschrieben: Seine
Bezug- und Einspeiseleistungen sind keine Messungen der Hauslast oder
PV-Erzeugung.

`pv_forecast_hour` hält pro Zielstunde den letzten prognostizierten Wert. Neue
Prognosen überschreiben in Influx dieselbe Zielstunde. Vollständige historische
Prognoseversionen bleiben allein in der unabhängigen SQLite-Sammlung erhalten.

Das Entfernen der alten Measurements aus der Firmware löscht keine alten Daten
im Influx-Bucket. Diese werden wie vereinbart auf dem Server entfernt.
