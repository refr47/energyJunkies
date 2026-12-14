# Content

Die Stromindustrie ist - nichtzuletzt der Zunahme der erneuerbaren Energien wie Windkraft oder PV - aufgewacht und lässt sich da immer neue Ideen "einfallen", die Problematik der Netzlast in den Griff zu bekommen. Die durch PV verursachte Netzlast ist für die bestehende Leitungsinfrastruktur eine Herausforderung, da das Stromnetz auf Ebene 7 nur zwischen 49.5 und 50.5 Hz schwanken darf. Die Grenzwerte werden durch die EControl überwacht.

Aus dieser Entwicklung entstand anfangs die Idee einer Überstromregelung für die Heißwasseraufbereitung (3-phasige Heizpatrone mit ausgeführter Sternschaltung), wobei im Zuge der Entwicklung die Funktionalität immer mehr ausgedehnt wurde und Richtigung Energiemanagement wandert.

### Ursprungsidee:

Es soll ein Produkt (Hardware, Software) geschaffen werden, welches als Überstromregler einen Teil des Energiemangements übernimmt. Damit soll überschüssiger PV-Strom - so umfangreich wie möglich - hausintern verbraucht werden für die Warmwasseraufbereitung. Als Frontend soll ein webbasiertes GUI zur Verfügung stehen, dass sowohl die Konfiguration als auch das Monitoring erlaubt. 

Die notwendige Platine ist eine Eigenentwicklung mit einem kleinen Microcontorller (ESP32). 

### Ausdehnung der Funktionalität

Anfangs war es eine klassische Entwicklung, wobei der Regler sich an einem PID Regler orientierte und sukzessive abgewandelt wurde. Die CodingAgents wie **codex** oder **claude** wurden sparsam eingesetzt und die Architektur war klassisch - also rein regelbasiert. Realisiert wurde dies in C/C++.

Wie eingangs beschrieben, änderten sich die Anforderungen, da ein Energiemanagement hilfreich ist, den Anforderungen der Netzwerkbetreiber (Aufteilung der Lasten, Einhaltung des genehmigten Bezugslimits, Änderung der Berechnung der Netzentgelte (1/4 Stunde Wert) gerecht zu werden. Dazu kam die Anforderung, unterschiedliche Bezugsquellen der Daten (z.B.  (Fronius) Wechselrichter oder AMIS-Reader zu berücksichtigen. Auch Loxone oder die Shelly-Palette wurden virulent. 

##### Zusätzliche (funktionale) Anforderungen:
- Verbrauchsüberwachung (neue Netzentgeltregelung),
- Ab-/Einschalten von Großverbrauchern,
- Berücksichtigung der Wetterprognosen,
- Visualisierung der Abläufe am GUI,
- Ausnutzen von Tarifangeboten (z.B. Nachttarif - Laden Akku)
- Legionellenüberwachung
- Inaktive Zeiten (Nachmodus)

##### Zusätzliche (nicht funktionale) Anforderungen:

Die Datenquellen (also jene Geräe, welche die notwendigen Daten liefern) sollen ausgeweitet werden auf

- AMIS Reader
- Fronius Solar API
- Huawei (Modbus)
- Modbus Support (AKKU Konfiguration)

Die Hinzunahme von Geräten wie Shelly oder Loxone bedingt die Verwendung von

- MQTT
- Aus Erfahrungen bei der Umsetzung/Realisierung der Ursprungsidee hat sich herausgestellt, dass das verwendete Arduino-Framework, welches für die Programmierung der Logik am ESP32 verwendet wurde, nur bedingt tauglich ist. Bibliotheken sind nicht immter fehlerfrei und insbesondere die Task-Verwaltung ist mangelhaft. Daher wurde zusätzlich das RTOS-System, auf dem das Arduino-Framework aufsetzt - hinzugezogen. Die gesamte Task-Verwaltung wird recht sauber von RTOS realisiert, wo u.a. auch die Stackverwaltung berücksichtigt ist. 

  


  Als Steuerzentrale wird ein uController - [esp32 mit kleinem Display](https://www.lilygo.cc/products/lilygo%C2%AE-ttgo-t-display-1-14-inch-lcd-esp32-control-board) - herangezogen. Dieser ESP ist mit WLAN und Bluetooth ausgestattet. Als Energiequellen stehen einstellbar zur Verfüung:
- AMIS-Reader
- Fronius Solar WEB API
- Huawei
- MQTT (z.B. Loxone mit MQTT-Anbindung)

  

## Installation /InBetriebnahme / Fehler
Unter [https://github.com/refr47/energyJunkies/blob/main/projects/sware/ohmPilotFronius/doc/install.md] ist eine Installationsanleitung zu finden, welche die einzelnen Schritte für eine erfolgreiche Installation Schritt für Schritt erläutert.
Es können natürlich noch Fehler oder seltsames Verhalten auftreten. Diese könnten unter [projects/sware/ohmPilotFronius/doc/install.md] dokumentiert werden und werden dann behoben. 

## Versionsverwaltung per GIT
Die installierbaren Versionen werden im "main"-Branch verwaltet und die Erweiterungen in einem separaten Branch. Nach einem erfolgreichen Test werden dann die Branches wieder in den Main-Branch integriert und die Version wird dann erhöht. Es wird mit der Version v0.9 bekommen

- Branch main: Basisfunktionalität (Heizstab-Regler mit Untersützung des Fronius-WR und AMIS-Reader (Siemens TD3511 Smartmeter), Temperaturüberwachung, minimaler Shelly-Support
- Branch shelly: Experimentielles im Umgang  mit Shelly-Produkten
- Branch enj: Testumgebung für ENJ für das Austesten der 4 Buttons
- Branch Powerregulation: kl. Beispiel von Bernhard für pid-Regler
- Branch loxone: Erweiterung des REST-Interfaces für Einbindung Loxone-Verwaltung, Reduzierung des Codes auf die Ansteuerung der Platine, kein Modbus/Fronius/amisReader-Support

## Anforderungen

Das Produkt wird in einen hardware- und softwareabhängigen Teil aufgespaltet. Es ist ein "Hobby"-Projekt, aber dennoch sollten die wesentlichen Anforderungen erfasst werden. Prinzipiell wird davon ausgegangen, dass die zu betreibenden Heiz/Lade -elemente einen 3-phasigen Anschluß haben, die dann einzeln angesteuert werden.

### HW

Der OhmPilot von Fronius kann dzt. um die gut € 1.000,-- erworben werden, d.h. die Entwicklungskosten für die HW sollten deutlich unterschritten werden (!)

* Die GPIOs des ESP32 werden mit 3.3 V betrieben. Über eine entsprechende TransistorSchaltung kann je Phase dann per Relais durchgeschaltet werden. Alternativ könnte ein Pegelwandler 3.3V auf 5V genutzt werdenererer
* 2 Temperatursensoren sorgen für einen "Not-Aus", d.h. wenn beispielsweise das Wasser schon 85° hat, darf nicht mehr geheizt werden. Sicherheitshalber werden 2 Sensoren verwendet für den Fall, dass einer ausfällt. Die gesteuerte Last könnte auch indirekt über ein Sicherheitsthermostat indirekt angeschlossen werden.
* Lage des Displays (vertikal | horizontal) ?
* Vorschläge von Ej - Blockschaltbilder liegen in **projects/ohmPilotFronius/**
* EJ-EMV Filter (Elektromagnetischer Filtervorsatz, auf diesen wird in der ersten Phase verzichtet bzw. Vorversuche gestartet)
-  EJ-Control Board (ESP32 TTGO, Eingabe, Ausgabe Schnittstellen, Versorgt über die Power Unit)
-  EJ-Power Unit1 (Phasenanschnitt mit Modul 2-10V vom Armin bzw. Modul 0-20mA vom Oliver, sehr große EMV Probleme, erste Hardware für Versuche)
-  EJ-Power Unit2 (PWM Endstufe, eventuell Schülerprojekt 23/24, große EMV Probleme)
-  EJ-Power Unit3 (Pulspakete, eventuell Schülerprojekt 23/24, wenig EMV Probleme, AMIS Zähler?)
-  EJ-Power Unit4 (eine Art 7 Takt Schaltung wie bei den alten E-Herd Platten, sehr wenig EMV Probleme, keine stufenlose Regelung)

#### Verbesserungsvorschläge
- Rote LED, welche eine Warnung/Fehler anzeigt; dieser wird zusätzlich am Display angezeigt
- die dzt. 4 Taster sollten mit einer Brücke einstellbar sein ; somit stehen 4 GPIOs zur Verfügung, die anderweitig eingesetzt werden können (potentialfreie Ausgänge, über Buchse ausführen
- PWM Verbindung herstellen (bei neuer Platine)
- 4 Schalter abänderung und verwenden für
  * S1: Zustands-/Fehler LED
  * S2: Relais ausführen
  * S3/S4: eventuell die anderen 2 auch als potentialfreien Ausgang ausführen (Relais)
- Shelly Einbindung (reine SW)

### SW

* Setup: Folgende Parameter sind benutzer- bzw. analagenabhängig:
  - Einstellung der WLAN-Zugangsdaten (SSID,Password)
  - IP-Adresse Modbus
  - Heizstableistung (für die rechnerische Festlegung der in das Heizsystem geleiteten Energie)
  - Einspeisebeschränkung (wieviel kW dürfen eingespeist werden)
 -  <del>PI-Regler für den 0-100 % Ausgang (Proportional(P),Integral(I),Differenzial(D)) - Default: P=1, I=0.5, D=0 (FLoat)</del>
  - <del>Regelbereich Hysterese für die PWM-Steuerung (z.B. 5.900, 5.800 - Hysterese: 100) - oder von Einspeisebeschränkung 100 Watt abziehen und Hysteresewert </del>
  - Für die Eingabe ist eine WebSite zu verwenden, wobei der uController (ESP32) bei der Erst-Inbetriebnahme oder Wechsel des Wlan-Einwählpunktes als AccessPoint fungiert. Die notwendigen Informationen (SSID,IP-Adresse) sind per Display anzuzeigen.
  - Die Setup-Basisdaten sind per EEProm zu sichern, die bei einem Restart dann herangezogen werden können. 
* Auf dem Display sollten die wichtigsten Informationen angezeigt werden können:
  - aktive Netzwerkverbindung
  - IP-Adresse
  - aktuelle Produktion, davon Überschuss
  - Zuteilung an die 3 Phasen
  - aktuelle Temperatur des Wasses, gemessen durch die 2 TempSensoren
  - Fehler
  - ?
* Die Kommunikation wird per WLAN durchgeführt, wobei regelmäßig zu prüfen ist, ob die WLAN-Verbindung noch funktioniert
  - ?? hat nur tagsüber Sinn
  - was passiert, wenn die Kommunikation nicht mehr funktioniert - Fehlermeldung am Display ( ! ), Abschalten des Reglers für den Heizstab
- Der WR wird per Modbus (TCP) angesteuert & setzt eine funktionierende WLAN-Verbindung voraus.
- Alternativ kann auch der AmisReader verwendet werden, wobei hier weniger Informationen zur Verfügung stehen. 
- Da Fronius bei der kostenlosen Variante die Verbrauchsdaten nur für 3 Tage loggt, kann der ESP32 diese mitloggen. Dafür ist jedoch ein CardReader notwendig.
- kleines REST-API, wo die wichtigsten Daten per Web verfügbar sind, die IP-Adresse steht ja auf dem DIsplay.
- Benachrichtigung per Email, dass irgend etwas passiert ist ( ? )
- Der Regler muss bei Erreichen des Temperaturlimits (per Setup-Dialog einstellbar) sämtliche Kanäle abschalten.
- Sofern ein Akku vorhanden ist, soll die Priorisierung einstellbar sein (d.h. wird zuerst der Boiler oder der Akku geladen).

## Offene Fragen
* Initialisierung/sETUP: Wenn Netzwerk nicht funktioniert, kommt man automatisch in den AccessPoint-Modus;
* ```Wenn beim Setup kein gültiges WLAN-Netzwerk vorgefunden wird, bootet der ESP32 im AP-Modus mit der Default-Adresse 192.168.4.1 und bietet dazu auch einen offenen Zugang namens "EnergyJunkies" an.```
* Was macht man bei auftretenden Fehlern?
* ```Diese werden sowohl am Display als auch am Web-Interface angezeigt.```

## Was einem sonst noch so einfällt

* Bezüglich Tag/Nacht-Betrieb: Prinzipiell macht die Steuerung nur dann Sinn, wenn Strom produziert wird -also tagsüber. Wahrscheinlich werden künftig unterschiedliche h-Strompreise angeboten werden, d.h. bei schönem Wetter ist mehr Solarstrom da und daher günstiger ( ? ) oder der Strom ist dann teuerer, wenn mehr gebraucht wird (z.B. vormittags). Einen Boiler muss man immer betreiben und hier könnte es Sinn machen, auch einen Nachtbetrieb einzuführen, da hier der Strom wahrscheilich günstiger ist.
* Es wäre für die Optimierung der Energiekosten (welcher Tarif ist für das Aufheizen/Aufladen am günstigsten) günstig, wenn man den Wetterbericht kennt, denn dann weiß man ja, ob genug Solarstrom vorhanden ist, den Task durchzuführen (z.B. Aufladen).
* Künftig werden wahrscheinlich variable Einspeistarife vorgegeben werden, variable Stromkosten für den Einkauf gibt es ja schon. Hier kann dann optimiert werden in Abstimmung mit einem eventuell vorhandenen Akku, wann wer wie geladen / in das Netz gespeist wird.
* Poolpumpe bzw. Poolwärmepumpe: Poolpumpe wälzt das Wasser im Becken um, egal welche Qualität das Wasser hat. Hier könnte in Verbindung mit einem Frequenzumformer die Leistung der Pumpe reduziert werden, wenn man weiß, welche Qualität das Wasser dzt. hat. Die Wärmepumpe kann ebenfalls in Abhängigkeit von Überstrom gesteuert werden (Ein- bzw. Ausschalten per TCP?)
* Setup: Jeder hat ja seine eigen Zugangsdaten - wie sollen diese am Besten berücksichtigt werden. Der geringste Aufwand ist die Erstellung eines eigenen setup.h-Files, in der sämtliche spezifische Daten eingetragen werden. Elegant wäre natürlich das Setup per Handy, wobei der ESP im Setup-Modus bootet und einen eigenen AP zur Verfügung stellt, in der sich eine App einwählt und dann die Zugangsdaten einstellt. Diese Daten werden dann ins Eprom verfrachtet - ``Ẁird so durchgeführt``
* Im Prototyp sind ja 4 zusätzliche Taster vorgesehen - es ist hier zu definieren, welche Funktionalität hier hinterlegt wird.
* Thema WLAN/Setup: ich hab bereits ein Projekt mit einem ESP2866 am Start und genau diese Problematik. Ich hab 2 Bibliotheken im Einsatz: 
  - [WIFI-Manager](https://github.com/tzapu/WiFiManager) Hotspot + Webserver für WLAN Konfiguration + eigenes Setup möglich (ums Speichern des eigenen Setups muss man sich selbst kümmern)
  * [WebConfig](https://github.com/GerLech/WebConfig)eigener Webserver ausschließlich für Konfiguration, Daten werden am FS gespeichert
* HomeKit Integration: ich hab bereits etliche Geräte mit Apple HomeKit im Einsatz und auch schon eigene Geräte HomeKit tauglich gemacht. Meine Idee wäre, einfach einen Schalter mit einem ESP zu simulieren (z.B. Stromüberproduktion-> Schalter ist ON, ...) Dieser Schalter lässt sich easy in die bestehende Infrastruktur einbinden und dank Homekit können dann eigene Abläufe konfiguriert werden -> "Schalter Stromüberproduktion" = ON -> schalte über einen Shelly (ebenfalls mit Homekit Firmware geflasht) den Warmwasserboiler ein. ```Zum Verständnis: HomeKit frägt die Steuerung periodisch ab und gibt dann - je nach vorhandenem Strom - ein "On" oder "Off" zurück - Schwelle für "On" (also wieviel (k)Watt) ist einstellbar```
* Shelly-Support: Die Shelly-Infrastruktur ist bezüglich Wachstum recht viral und Shelly bietet neben einer funktionierenden App auch ein REST- und MQTT-Interface an. Shelly brauchen eine intakte WLAN-Verbindung und schalten ab, wenn kein Netzwerk verfügbar ist (z.B. Abschalten während der Nachtstunden). Man muss Shelly dann manuell per App einschalten - ein Reconnect wird dzt. nicht unterstützt. 

# IDE/PlatformIO

<ol>
    <li>[C/C++ COmpiler mit Platformio](https://alsaibie.github.io/embedded_ccpp/ide_setups/pio_for_host/)
    </li>
</ol>
## Links & Foren
<ol>
<li>
Photovoltaik Form [Photovoltaik Form](https://www.photovoltaikforum.com/thread/50214-gen24-modbus-tcp/)
</li>
    <li>
        [TTGO ESP] (https://www.lilygo.cc/products/lilygo%C2%AE-ttgo-t-display-1-14-inch-lcd-esp32-control-board)
    </li>
    <li>
        Mark Down Formatierung (https://www.markdownguide.org/cheat-sheet/#extended-syntax)
    </li>

</ol>
