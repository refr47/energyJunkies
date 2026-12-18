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

**Architektur / Programmierparadigma -Wechsel*
Durch den Einzug von leistungsfähigen AI-basierten Agents wie **codex** oder **claude** hat sich das geamte Software-Engineerung-Umfeld drastisch geändert, wobei die Agents immer mehr die Codierung übernehmen. Dies reduziert die Fehleranfälligkeit und erhöht die Produktivität. Es verbleibt die Aufgabe der Spezifikation, d.h. die formale Beschreibung, welcher Code zu generieren ist. Dies kann recht schnell dazu führen, dass dieser relativ schnell wächst und die Komplexität ziemlich schnell zunimmt, sodass der "menschliche Programmierer" schnell die Übersicht verliert.

* Rein regelbasierter Code stößt bei Mehrgrößen-Optimierungen (PV-Prognose, dynamische Tarife, Batterie-SoC, Wärmepumpe, Wallbox) an seine Grenzen und wird zu komplex und damit fehleranfällig.
* Da reine neuronale Netze keine harten Sicherheitsgrenzen (z. B. Mindestlaufzeiten, Netzvorgaben) garantieren, wird eine **hybride Architektur** gewählt: Harte Regeln bleiben bestehen, komplexe Optimierungen übernehmen spezialisierte Modelle.

### AI-basierte Entwicklung (Phase 3)
Wie schon erwähnt, nimmt die Komplexität - gerade bei AI erzeugtem Code - relativ rasch zu. Daher wird der komplexe Teil auf eine AI ausgelagert und die Standards werden herkömmlich realisiert (hybrider Ansatz). Dafür müssen jedoch entsprechende Daten gesammelt werden, damit eine lokale AI programmatisch eingesetzt werden kann. 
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
| **Zusatzinformationen** | • Wetterprognose & Verbrauchsstatistiken<br>• Verbrauchsdaten der Hauptverbraucher<br>• EVU-Vorgaben / Tarifdaten |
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
* Task- und Stack-Verwaltung
* Semaphoren und Thread-Sicherheit

### Kommunikation (MQTT)
Für das Zusammenspiel vieler verschiedener Datenquellen und Verbraucher wird **MQTT** eingesetzt. Es bietet ein stabiles, leichtgewichtigeres Kommunikationsnetzwerk, das programmatisch sauber beherrschbar bleibt.

### Web-GUI (Vue.js)
Das Frontend wurde mit **Vue** (unterstützt durch *Codex*) entwickelt und gliedert sich in folgende Bereiche:
* **Dashboard:** Übersicht, Energie, Heizung, System
* **Energiemanagement:** Energie-Tagesplan, Lokale Viertelstunde
* **Setup:** Systemkonfiguration

### Dokumentation & Versionsverwaltung
* **Code-Doku:** Automatisiert generiert via **Doxygen** und **Graphviz** (teilweise aufbereitet mit *Codex*).
* **Installation:** Schritt-für-Schritt-Anleitung in der [install.md](sware/server/Documentation/install/install.md).
* **Git-Workflow:** Produktive, installierbare Releases liegen im `main`-Branch; die laufende Entwicklung findet in separaten Feature-Branches statt.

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

* **WLAN & Erst-Setup:** Statt einer statischen `setup.h`-Datei bootet der ESP32 im Setup-Modus als eigener Access Point (AP). Zugangsdaten werden per Web-Oberfläche/App eingegeben und im EEPROM/Flash gespeichert (bekannte Ansätze: *WiFiManager* oder *WebConfig*).
* **Dynamische Tarife & Nachtbetrieb:** Nutzung günstiger Nacht- oder Börsenstromtarife zum Laden des Akkus bzw. Aufheizen des Boilers, falls die Wetterprognose wenig PV-Ertrag vorhersagt. Perspektivisch auch Abstimmung auf variable Einspeisetarife.
* **Pool-Steuerung:** Drehzahlregelung der Poolpumpe über Frequenzumformer je nach Wasserqualität; Schalten der Pool-Wärmepumpe bei PV-Überschuss (z. B. per TCP).
* **Apple HomeKit:** Simulation eines virtuellen Schalters am ESP32 (*„PV-Überschuss = ON“* ab einstellbarer Watt-Schwelle), um bestehende HomeKit-Geräte (z. B. geflashte Shellys) ohne komplexe Logik anzusteuern.
* **Shelly-Besonderheit:** Shellys lassen sich gut per REST/MQTT einbinden, schalten sich aber bei WLAN-Verlust (z. B. Nachtabschaltung des Routers) ab und erfordern aktuell ein manuelles Wiedereinschalten per App.
