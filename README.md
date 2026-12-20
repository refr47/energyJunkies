# PV-Überstromregelung & Energiemanagement

## 1. Hintergrund & Motivation
Durch die Zunahme erneuerbarer Energien (Windkraft, Photovoltaik) steht die bestehende Leitungsinfrastruktur vor großen Herausforderungen. Die Netzbetreiber reagieren mit unterschiedlichen Maßnahmen.

Daraus entstand die ursprüngliche Idee einer **Überstromregelung für die Heißwasseraufbereitung** (3-phasige Heizpatrone in Sternschaltung). Im Laufe der Entwicklung wuchs der Funktionsumfang jedoch stetig in Richtung eines  **HomeEnergiemanagementsystems (HEMS)**.

---

## 2. Projektentwicklung - AI basierte Entwicklung

### Ursprungsidee (Phase 1)
* **Ziel:** Überschüssigen PV-Strom möglichst vollständig hausintern für die Warmwasseraufbereitung nutzen.
* **Hardware:** Eigenentwickelte Platine mit einem **ESP32-Mikrocontroller** und kleinem Display.
* **Software:** Klassische, regelbasierte Architektur in **C/C++** (angelehnt an einen abgewandelten PID-Regler).
* **Frontend:** Webbasiertes GUI für Konfiguration und Monitoring.

### Erweiterung zum Energiemanagement (Phase 2)
Neue Vorgaben der Netzbetreiber (Lastaufteilung, Einhaltung von Bezugslimits, 15-Minuten-Abrechnungsintervalle bei Netzentgelten) sowie die Integration weiterer Systeme (Loxone, Shelly) erforderten eine Neuausrichtung.

**Architektur / Programmierparadigmen-Wechsel / Neuausrichtung**
Durch den Einzug von leistungsfähigen AI-basierten Agents wie **codex** oder **claude** hat sich das geamte Software-Engineerung-Umfeld drastisch geändert, wobei die Agents immer mehr die Codierung übernehmen. Dies reduziert die Fehleranfälligkeit und erhöht die Produktivität. Es verbleibt die Aufgabe der Spezifikation, d.h. die formale Beschreibung, welcher Code zu generieren ist.

Die Agents erledigen dies in der Regel schon recht gut und damit wächst auch die Komplexität. Dies kann beispielsweise durch aufwendige Algorithmen, komplizierte Klassenstrukturen oder Verwendung von anspruchsvollen Spracheigenschaften (speziell C++ in Verbindung mit Templates) verursacht werden. Damit kann die Übersicht schnell verloren gehen, wobei dies insbesondere bei logischen Fehlern zu aufwendigen Recherchen führt:
* Rein regelbasierter Code stößt beispielsweise bei Mehrgrößen-Optimierungen (PV-Prognose, dynamische Tarife, Batterie-SoC, Wärmepumpe, Wallbox) an seine Grenzen und kann schnell eine Komplexität erreichen, die nur mehr schwer zu durchschauen ist.
* Reine neuronale Netze garantieren keine harten Sicherheitsgrenzen (z. B. Mindestlaufzeiten, Netzvorgaben)
* Es wird eine **hybride Architektur** angepeilt: Harte Regeln bleiben bestehen, komplexe Optimierungen übernehmen spezialisierte Modelle.

### AI-basierte Entwicklung (Phase 3 - in Planung)
Wie schon erwähnt, nimmt die Komplexität - gerade bei AI erzeugtem Code - relativ rasch zu. Daher soll der komplexe Teil auf eine AI ausgelagert und harte Regeln (z.B. 1/4 Stunden Messung des Netzbetreibers) werden herkömmlich als Regel realisiert (hybrider Ansatz). Dafür müssen jedoch entsprechende Daten gesammelt werden, damit eine lokale AI programmatisch eingesetzt werden kann. 

---

## 3. Anforderungen (Update)

### Funktionale Anforderungen (Ursprung)
* **Heizpatronensteuerung (3-phasig):** Boilerheizung mit nach aussen geführter Sternschaltung, damit jede einzelne Phase einzeln angesteuert werden kann
### Funktionale Anforderungen (Erweiterung)
* **Tarif- & Wetteroptimierung:** Einbindung von Wetterprognosen sowie Ausnutzung dynamischer Stromtarife (z. B. Akku-Ladung zum Nachttarif oder "Vorheizen" des Boilerwassers, wenn nächsten Tag die Sonne nicht scheint)
* **Verbrauchsüberwachung:** Anpassung an die neue Netzentgeltregelung (1/4-Stunden-Werte).
* **Lastmanagement:** Gezieltes Ein- und Ausschalten von Großverbrauchern (z. B. Poolpumpe, Wärmepumpe).
* **Dynamische Verteilung** Verteilung der Heizzeiten auf ein einstellbares Zeitfenster  (ist insbesondere bei schlechtem Wetter hilfreich, damit wird schon bei einem möglichen Erreichen der Mindesttemperatur geheizt und je nach Wetterprognose getrachtet, möglichst "sanft" während des Zeitfensters zu agieren.
* **Daten Sammlung** Für den späteren hybriden Ansatz sind dafür wichtige Datenpunkte zu archivieren
* **Sicherheit & Komfort:** Legionellenüberwachung und konfigurierbarer Nachtmodus (inaktive Zeiten).
* **Visualisierung:** Darstellung aller Abläufe im Web-GUI.

### Nicht-funktionale Anforderungen & Datenquellen
Damit das HEMS alle Aufgaben erfüllen kann, müssen bestimmte Basisdaten vorliegen. Der **AMIS-Reader** liefert beispielsweise nur den aktuellen Netzbezug/-einspeisung – ohne Wechselrichter-API fehlen Informationen zu Akku und PV-Ertrag, was den Funktionsumfang einschränkt.

| Kategorie | Benötigte Daten / Schnittstellen |
| :--- | :--- |
| **Basisdaten (Obligatorisch)** | • PV-Ertrag<br>• Akku: Ladezustand (SoC), Laden/Entladen<br>• Öffentliches Netz: Einspeisung / Bezug |
| **Zusatzinformationen** | • Wetterprognose & Verbrauchsstatistiken<br>• Verbrauchsdaten der Hauptverbraucher<br>• EVU-Vorgaben / Tarifdaten / Verteilung des Stroms auf die Phasen |
| **Unterstützte Protokolle / APIs** | • AMIS Reader<br>• Fronius Solar API<br>• Huawei (Modbus) & allgemeiner Modbus-Support (Akku)<br>• MQTT |

### Zu archivierende Daten:
#### Netzanschluss & Hausverbrauch (Die Basis)
- Saldierende Wirkleistung (in Watt). Ein positiver Wert bedeutet Netzbezug, ein negativer Wert Netzeinspeisung.
- Zählerstände (in kWh). Bezug  und Einspeisung  zur Bilanzierung von Autarkiegrad und Eigenverbrauchsquote.
- Phasenströme (L1, L2, L3). Wichtig als Überlastschutz (Lastmanagement), besonders wenn gleichzeitig gekocht und das E-Auto mit 11 kW geladen wird.

#### Erzeugung & Batteriespeicher
- Aktuelle PV-Leistung (in Watt). 
- Batterie-Ladezustand (SoC in %). Zeigt, wie viel Energie noch als Puffer für die Nacht oder Spitzenlasten verfügbar ist.
- Lade- und Entladeleistung (in Watt). Ermöglicht es beispielsweise das Entladen des Heimspeichers ins E-Auto zu verhindern (Stichwort: Umladeverluste vermeiden).


####  Große Verbraucher & Steuerbarkeit

- Wallbox / E-Auto. Aktuelle Ladeleistung, Mindestladestrom (meist 6 A pro Phase), Phasenumschaltung (1-phasig vs. 3-phasig für PV-Überschussladen) sowie Fahrzeug-SoC und gewünschte Abfahrtszeit.
- Wärmepumpe & Warmwasser. Aktuelle elektrische Leistungsaufnahme, Pufferspeicher-/Warmwassertemperatur 
- Großgeräte (Wärmepumpe - EVU). Restlaufzeit und Startbereitschaft () für Geschirrspüler, Waschmaschine und Trockner.

####   Externe Prognose- & Tarifdaten

- PV-Ertragsprognose. Stündliche Vorhersage basierend auf Dachausrichtung, Neigung und Wetterdaten – entscheidend, um den Speicher bei viel angekündigter Sonne erst mittags zu laden (Vermeidung der Mittagsabregelung).
- Dynamische Strompreise & Netzentgelte. Stündliche bzw. viertelstündliche Börsenpreise sowie zeitvariable Netztarife, um bei geringem Solarertrag (im Winter) den Speicher oder das E-Auto in den billigsten Nachtstunden zu laden.

---

## 4. Software-Architektur & Infrastruktur

### Firmware (ESP32 & RTOS)
Das reine Arduino-Framework erwies sich für komplexe Aufgaben als unzureichend (mangelhafte Task-Verwaltung, fehleranfällige Bibliotheken). Daher nutzt das System direkt die darunterliegenden **FreeRTOS-APIs** für:
* Prozesse
* Stackverwaltung 
* Nebenläufigkeietn
* Synchronisation

### Kommunikation (MQTT)
Für das Zusammenspiel vieler verschiedener Datenquellen und Verbraucher wird **MQTT** eingesetzt. Es bietet ein stabiles, leichtgewichtigeres Kommunikationsnetzwerk, das programmatisch sauber beherrschbar bleibt.
Der MQTT-Service kann auf einem Rasperry oder sonst wo laufen.  Wenn er fehlt, reduziert sich das System auf die Ursprungsidee (Heizpatronensteuerung)

### Web-GUI (Vue.js)
Das Frontend wurde mit **Vue** und **tailwind** (unterstützt durch *Codex*) entwickelt und gliedert sich in folgende Bereiche:
- **Dashboard:** mit den Tabs:
    - [Boilermanagement](sware/server/Documentation/gui/guiDashboard0.png)
    - [Energiebilanz](sware/server/Documentation/gui/guiDashboard1.png) 
    - [Tagesplan](sware/server/Documentation/gui/guiDashboard2.png) 
    - [Legionellen](sware/server/Documentation/gui/guiDashboard3.png) 
    - [Energievorhersage](sware/server/Documentation/gui/guiDashboard4.png)
    - [Netzwerk](sware/server/Documentation/gui/guiDashboard5.png)
- **Setup:** mit den Tabs:
    - [Netzwerk und Geräte](sware/server/Documentation/gui/guiSetup0.png)  
    - [Heizung und Speicher](sware/server/Documentation/gui/guiSetup1.png)  
    - [Datendienst](sware/server/Documentation/gui/guiSetup2.png)  
    - [Abfragen und Zeiten](sware/server/Documentation/gui/guiSetup3.png)  

* **Energiemanagement:**  mit den Tabs:
    - [Netzbezug](sware/server/Documentation/gui/guiEnergie0.png)
    - [Viertelstundenbezug](sware/server/Documentation/gui/guiEnergie1.png)


### Dokumentation & Versionsverwaltung
* **Code-Doku:** Automatisiert generiert via **Doxygen** und **Graphviz** (teilweise aufbereitet mit *Codex*),  [Dokumentation in HTML](sware/server/Documentation/html/index.html)
* **Installation:** Schritt-für-Schritt-Anleitung in der [install.md](sware/server/Documentation/install/install.md).
* **Git-Workflow:** Produktive, installierbare Releases liegen im `main`-Branch; die laufende Entwicklung findet in separaten Feature-Branches statt.

---

## Tools

Durch die erwähnte Erweiterung der Funktionalität sind externe Dienste notwendig. Dies werden insbesondere für die geplante Aufnahme eines AI-Modells und für Influx verwendet und sind optional.

Da im gegenständlichen Fall Loxone eingesetzt wird für die Steuerung und Loxone kein MQTT mitbringt, wird die PluginPlattform [Loxberry](https://wiki.loxberry.de/)eingesetzt, welche u.a. auch auf einem Raspberry eingesetzt werden kann. Hier können dann auch die notwendigen Tools wie [influxdb](https://www.influxdata.com/), [grafana](https://grafana.com/) und python in Betrieb genommen werden.  

#### Influx/Grafana
 Influx/Grafana wird vom esp32 mit Daten beliefert. Dazu muss nach der Installation von Influx im Setup 
- URL
- Organisation
- Access Token 
- Bucket

eingetragen werden, das Häkchen gesetzt und in platformio.ini das Define -DFEATURE_INFLUX=1 gesetzt sein. 

#### Data Collector 
Die notwendigen Daten müssen gesammelt werden für die Auslagerung der Optimierung auf die AI; da der ESP32 nur begrenzt persistenten Speicher bietet und der µController auch nicht dafür vorgesehen ist, wird das Speichern einer sqliteDB übertragen, die auf den loxberry läuft.
Die notwendigen Daten werden per MQTT angeleifert und ein kleines Python-Script subskribiert die Topics und schreibt diese Daten in die SQLite. 


Die genaue Dokumentation zu SQLITE ist [hier](sware/server/tools/README-energy-collector.md) zu finden. Die Python-Implementierung wird als Service gestartet,

#### Aggregation von Daten
In der Auswertung des WebClients ist auch die ANzeige aggregierter Datenverläufe vorgesehen. Dies leistet analog dem Data Collector auch ein externes Python Script und wertet dazu die oben beschriebene [SQLite ](sware/server/tools/README-energy-collector.md) aus.


**Hinweis zu den Python Scripts** Da ein Modul installiert wird, empfieht es sich, ein virtuelles Python Environment einzurichten. 
python3 -m venv .venv
source .venv/bin/activate
pip install -r ......

---

## 5. Hardware-Konzept

### Sicherheit & Peripherie
* **Schaltausgänge:** Die 3,3V-GPIOs des ESP32 steuern über Transistorschaltungen (oder 3,3V-zu-5V-Pegelwandler) die Relais der einzelnen Phasen.
* **Temperatur-Not-Aus:** Zwei redundante Temperatursensoren schalten das System bei Überschreiten einer Grenztemperatur (z. B. 85 °C) ab. Optional kann ein zusätzliches Sicherheitsthermostat vorgeschaltet werden.
* **Offene Punkte:** Display-Ausrichtung (vertikal vs. horizontal) sowie Belegung der 4 Taster am Prototyp.
* **Schaltpläne:** Blockschaltbilder liegen im Verzeichnis `projects/ohmPilotFronius/`.

### Baugruppen & Leistungseinheiten (Evaluierung)
* **EJ-Control Board:** ESP32 TTGO mit Ein-/Ausgabeschnittstellen (Versorgung über Power Unit).
* **EJ-EMV-Filter:** Elektromagnetischer Filtervorsatz (in Phase 1 zurückgestellt bzw. in Vorversuchen).

| Variante | Technologie | Status / Bewertung |
| :--- | :--- | :--- |
| **EJ-Power Unit 1** | Phasenanschnitt (2–10V / 0–20mA Modul) | Erste Versuchshardware; **sehr große EMV-Probleme** |
| **EJ-Power Unit 2** | PWM-Endstufe  | **Große EMV-Probleme** |
| **EJ-Power Unit 3** | Pulspakete  | **Wenig EMV-Probleme** (Kompatibilität mit AMIS-Zähler prüfen) |
| **EJ-Power Unit 4** | 7-Takt-Schaltung (wie E-Herd-Platten) | **Sehr wenig EMV-Probleme**, aber keine stufenlose Regelung |

---

## 6. Offene Ideen & Notizen zur Weiterentwicklung


* **Dynamische Tarife & Nachtbetrieb:** Nutzung günstiger Nacht- oder Börsenstromtarife zum Laden des Akkus bzw. Aufheizen des Boilers, falls die Wetterprognose wenig PV-Ertrag vorhersagt. Perspektivisch auch Abstimmung auf variable Einspeisetarife.
* **Pool-Steuerung:** Drehzahlregelung der Poolpumpe über Frequenzumformer je nach Wasserqualität; Schalten der Pool-Wädrmepumpe bei PV-Überschuss (z. B. per TCP).
* **Apple HomeKit:** Simulation eines virtuellen Schalters am ESP32 (*„PV-Überschuss = ON“* ab einstellbarer Watt-Schwelle), um bestehende HomeKit-Geräte (z. B. geflashte Shellys) ohne komplexe Logik anzusteuern.
* **Shelly-Support:** Shellys lassen sich gut per REST/MQTT einbinden, schalten sich aber bei WLAN-Verlust (z. B. Nachtabschaltung des Routers) ab und erfordern aktuell ein manuelles Wiedereinschalten per App.
