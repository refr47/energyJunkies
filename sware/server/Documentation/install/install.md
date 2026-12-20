# Content

Anleitung für das Flashen des Projekts (EnergieJunkies/Ohmpilot) mit Hilfe von PlatformIO

## Versionen

v0.9  Erste Version
v2.5  Umsellung GUI auf VUE, Erweiterung der Funktionalität
.

## Voraussetzungen /  PlatformIO als IDE / VsCode / PlugIns

- PlatformIO
  Das Plugin für VSCode sollte vorinstalliert sein und funktioniert recht gut. 
- C/C++ Plugin
- Beautifier für Syntaxhilighting
- esp-idf (PlatformIO Plugin)
- git
- esp-idf (Ökosystem) [https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/index.html], wobei mittels esp-idf Plugin auf dieses Verzeichnis zu verweisen ist.

Das Projekt via Github clonen; PlattformIO wird die gesamte Toolchain des esp32 installieren; zusätzlich werden die Abhängigkeiten (Libs) aufgelöst und heruntergeladen. Dies kann - je nach Internetverbindung - schon eine Zeit dauern. PlattformIO installiert sämtliche Tools und abhängige Bibliotheken im Home-Verzeichnis.

**Hinweis**: 
- PlatformIO reagiert besonders empfindlich bei knappen Ressourcen (z.B. kleines /tmp-Verzeichnis); hier lohnt sich dann das Umlegen auf ein Filesystem-Directory
- PlatformIO ist in Phyton realisiert und benötigt daher eine lauffähige Version in der aktuellen Version.

## Implementierung

Der ESP32 läuft prinzipiell auf RTOS und kann auch in diesem Modus programmiert werden ([https://tutoduino.fr/en/discover-freertos-on-an-esp32-with-platformio/]()). Die Anzahl der verfügbaren Bibliotheken für RTOS ist überschaubar, daher werden Bibliotheken des ARduio-Frameworks verwendet.

Die grundsätzliche Prozess-Steuerung, Nebenläufigkeiten, Stackverwaltung wird jedoch auf RTOS-Funktionen ausgelagert. Daher gibt es in der main-FUnktion noch die Funktion **setup()**, wo im Zuge des Bootens die Software geladen und konfiguriert wird. Der für Arduino typische **loop()**-Bereich fällt weg.

 Prinzipiell kann C bzw. C++ eingesetzt werden, wobei aber bei bestimmten Objekten (z.B. String) Vorsicht geboten ist, da die dynamische Speicherverwaltung teilweise Probleme aufwirft, die dann zum Absturz des Programmes führen und es zu einem Neustart kommt. Im ungünstigen Fall kommt es zu einer Loop (Fehler, booten). Die Bibliotheken weisen teilweise eine geringe Qualität auf und können aufgrund auftretender Seiteneffekte zu Problemen führen. 
 
 Grundsätzlich ist der ESP32 ein reichlich ausgestatteter µController, der im Hybridmodus (RTOS/Arduino FW) betrieben werden kann. 

Durch den Einsatz von **codex** bzw. **claude** wird die Codierung überwiegend maschinell erzeugt. Dies führt - wie schon angeführt - zu unerwarteter Komplexität, sodass in Phase 3 ein hybrider Ansatz - komplexe Aufgaben durch KI - harte Regelungsaufgaben via herkömmlicher Regeln - gewählt wird. Dazu müssen aber noch die notwendigen Daten gesammelt werden.


## Display Configuration

Das verwendete Display (lilygo-s3) wird über den SPI-Bus angesteuert und die entsprechende Bibliothek muss dafür konfiguriert werden. Ansonst bleibt es dunkel.
Der Config-File **_User_Setup_Select.h_** befindet sich im TFT*eSPI-Verzeichnis und hat hat innerhalb der Direktive \_USER_SETUP_LOADED* nur einen Eintrag in der Nähe von Zeile 134: _#include <User_Setups/Setup206_LilyGo_T_Display_S3.h> // For the LilyGo T-Display S3 based ESP32S3 with ST7789 170 x 320 TFT;_ ansonst ist alles auskommentiert.

[User_Setup_Select.h](./tft/User_Setup_Select.h)

**Hinweis** Es werden hier nur Basisinformationen angezeigt, da die Hardware meist im Keller neben einem Boiler installiert ist. 

## Temperatur-Sensorik

Es werden 2 Temperaturfühler eingesetzt, die beim/am Boiler anzubringen sind. Es wird der Mittelwert der zwei Fühler genommen. Normalerweise stehen extra Einführungslöcher bereit. Die eingesetzten Fühler arbeiten relativ genau und die gemessene Temperatur hängt natürlich vom Standort der Messung ab. Die gemessene Temperatur als Mittelwert wird im WebInterface angezeigt und ist abzugleichen mit der Temperaturanzeige des Boilers. Die Ausschaltwerte sind entsprechend anzupassen. Als "Hardware-Sicherung" wirkt der Temperaturregler am Boiler, der bei Erreichen der Temperatur ausschaltet.

Der eingesetzte Regler bzw. die Steuerung hat keine Informationen über diesen Temperaturregler und wenn dieser ausschaltet, wird - wenn die eingestellte Temperatur noch nicht erreicht wird - der Boiler trotzdem angesteuert. Im WebInterface werden dann die Phasen dann gegebenfalls als aktiv gekennzeichnet, obwohl die Heizung nicht mehr wirksam ist.

## Energiequellen (wer stellt die aktuellen Energiedaten zur Verfügung)
Dzt. werden 4 unterschiedliche Datenquellen zur Verfügung gestellt, die dann via platform.ini und setup im Client GUI einstell-und kofigurierbar sind. Es kan naturgemäß immer nur eine Energiequelle definiert werden.
- Amis Reader
- Fronius Solar Web API
- Huawei Modbus
- MQTT (z.B. Loxone stellt diese via MQTT zur Verfügung); die verwendeten Topics sind unter [mqttTopics.cpp][def] zu finden.

Die Auswertung hängt eng mit der gewählten Energiequelle zusammen, denn je mehr Daten zur Verfügung stehen, desto besser kann der Regler dann das System steuern.
Amis Reader stellt nur die aktuelle Einspeisung/Bezug vom öffentlichen Netzwerk zur Verfügung. Alle restlichen Energiequellen liefern zusätzliche Informationen über einen optionalen Akku (Laden/Entladen, Ladezustand), aktueller Verbrauch, Aufteilung zwischen Akku und öffentliches Netz usw. 

Damit wird auch das GUI relativ umfangreich, da es dann zusätzliche Aufgaben wie Miteinbeziehung der Wetterprognose, eine kleine KI zur Verbesserung der Prognose, Legionellenüberwachung, Verteilung der Heizperioden über eine einstellbare Periode, Überwachung des Leistungsbezuges (für künftige Netzgeldabrechnung),usw. anzuzeigen sind.

**HInWEIS**
Für die Phase 3 ist MQTT notwendig, da die umfangreiche Funktonalität in Bezug auf ein Energiemanagement durch Kommunikaiton mit den wichtigsten Geräten durchgeführt werden kann.

## Flashen / OTA Support

Prinzipiell gibt es 2 unterschiedliche Wege, den ESP32 zu flashen bzw. die Log-Meldungen via serielle Kommunikaiton (UART) auszuwerten:

- via USB - ESP ist via USB mit Device verbunden
- via OTA (Over The Air) Flashen und Ausertung via WLAN

OTA wird vom ESP32 unterstützt und die serielle Schnittstelle muss im Falle eines OTA über ein TCP-Socket umgelenkt werden. Dies ist schon berücksichtigt und wird - wenn OTA gewählt wird - automatisch gestartet.
Dazu wird in Platform.io eine eigene Section eingeführt, die dann im Terminalbetrieb auch verwendet werden kann:

```bash
[env:lilygo-t-display-s3-ota]
extends = env:lilygo-t-display-s3
upload_protocol = espota
upload_port = 10.0.0.214
upload_flags = --host_port=3233
monitor_port = socket://10.0.0.214:4444
```
!! **Upload_port** und **Socket** muss entsprechend eingestellt werden



## Verschiedene Flash-Bereiche


Der ESP32 stellt intern ein FlashFilesystem (LittleFS) zur Verfügung, welche vom FlashSpeicher für das Programmimage getrennt ist und von diesem quasi "gemounted" werden kann. Das LittleFS-System wird in diesem Projekt für die Speicherung des WebClients (also der html-files und allen dazugehörigen Ressourcen) verwendet. Diese liegen im Projekt im Ordner "data".

Der data-Bereich enthält den WebClient. Bei eienm VUE-Projekt müssen die *.vue-Files zuerst transpiliert werden und dann in den data-Bereich kopiert werden.


##### Dementsprechend gibt es 2 verschiedene Flashvorgänge.

- a) Flashen des Filessystem-Bereichs
- b) Flashen des Programm Images

Beides sind separate Vorgänge. Wenn am Client keine Änderungen sind, braucht dieser Bereich auch nicht reflasht werden, sondern es genügt ein einmaliger Flashvorgang.

ad a) Flashen Filesystem (im Projekt das  **data** - Directory

- (UART) pio run --target buildfs --target uploadfs
- (OTA)  PLATFORMIO_UPLOAD_FLAGS='--auth=pwd' pio run -e lilygo-t-display-s3-ota -t uploadfs
   pwd: Password WLAN

ad b) Flashen des Programm-Images
- (UART) pio run -e lilygo-t-display-s3  -t upload
- (OTA)  PLATFORMIO_UPLOAD_FLAGS='--auth=pwd' pio run -e lilygo-t-display-s3-ota -t upload
   pwd: Password WLAN

Falls aus irgendwelchen Gründen der ESP32 in einer Bootloop hängt, muss alles gelöscht werden mit


pio run --target erase


Dazu den Reset-Button drücken und dann unmittelbar darauf das Erase-KOmmando absetzen.

**HINWEIS:** Falls ein schwerwiegender Fehler den ESP32 in einen undefinierten Zustand versetzt, wird dies in einem Stacktrace angezeigt und der ESP32 bootet neu. Dieser Stacktrace kann im OTA-Modus naturgemäß nicht angezeigt werden. Diese funktioniert nur via UART (USB).


## Konfiguration in ***platformio.ini***

Diese Initialisierung-/Configdatei ist zentraler Bestandteil für das Laden von Bibliotheken und dem Compile-Vorgang, der u.a. durch diverse ***Defines*** gesteuert wird (bedingtes Compile). Im Sourcecode ist dann oftmals die ***ifdef*** Anweisung zu sehen, dass bestimmte Teile vom COmpile-Vorgang ein- bzw. ausschließt. Die wichtigsten Flags wären:

***Hinweis***: Der Aufbau der [platformio.ini](../../platformio.ini) ist übsichtlich strukturiert und selbst erlärend. d

### Einstellen der Datenquellen:
- Es kann nur eine per Define eingestellt werden, wobei dann im Gui unter Setup die notwendigen Daten (z.B. IP-Adresse) einzutragen ist.
- Es kann immer nur eine Datenquelle selektiert werden, für die dann auch der entsprechende Code erzeugt wird. Wenn mehrere ausgewählt werden, ist das Ergebnis nicht definiert und der Algorithmus wird nicht mehr korrekt funktionieren. **Es wird nicht überprüft, ob diese Bedingung eingehalten wird**.

- AMIS-Reader:
  -DAMIS_READER_DEV=1
- HUAWEI:
  -DHUAWEI_MODBUS=1 
- Fronius Solar API:
  -DFRONIUS_SOLAR_API=1
	-DFRONIUS_IV=1
- MQTT:
  -DFEATURE_MQTT=1
- LOXONE:
  -DLOXONE_API=1

**Hinweis zu Loxone**: Loxone wird per MQTT eingebunden 

### Wetterprogonose

-DWEATHER_API='"https://api.open-meteo.com"'

### Infux

-DFEATURE_INFLUX=1

### Shelly

 -DSHELLY=1
 
  **Hinweis**: Derzeit nur eingeschränkter Support



## Dokumentation
Die [Dokumentation](../Documentation/html/index.html) wurde mittels doxygen & graphviz erstellt 

## Herunterladen per GIT

Das VSCode-Plugin ist relativ genau und funktioniert ohne Probleme. Für das erstmalige Herunterladen empfiehlt sich die console-basierte Methode per ``git clone https://github.com/htlWels/energyJunkies.git``
Sodann kann VSCode gestartet werden im ``energiejunkies``-Ordner. Hier kann es passieren, dass PlatformIO die Initialisierungsdatei nicht auf Anhieb findet. Es gibt hier den Button "Pick Folder" und dieser öffnet einen FileDialog. Dann sucht man unter ``projects/sware/`` den Ordner ``ohmPilotFronius``. Bei der Erstinstallation dauert es - je nach Internetanbindung - schon eine Zeit, bis PlatformIO fertig ist. PlatformIO ist via Python realisiert und braucht daher auch Ressourcen in Form von RAM.

## Compile/Flash

Der Compile-/Flashvorgang kann per GUI (z.B. VSCode mit PlatformIO-Plugin) oder mit den pio-Befehlen durchgeführt werden, die oben beschrieben worden sind.

## Inbetriebnahme

Der E-Harvester speichert sich die Konfigurationsdaten im Flash-Speicher und die REST-Schnittstelle bedient sich dieser Daten und speichert dort diese auch wieder ab.



### Access-Point Modus

- Falls sich der ESP nicht in das im Setup hinterlegte WLAN einloggen kann, geht er in den AP-Modus und stellt ein eigenes WLAN zur Verfügung; dieses wird auch am Display angezeigt und ist frei (d.h. kein Benuter/Password).
  - Default-Adresse: **192.168.4.1**
  - Default ESSID: **Energy Junkies**
- Nun kann man sich in dieses WLAN einwählen und obige IP-Adresse per Browser aufrufen. Man gelangt dann zu einem Login-Dialog, wobei hier der Fallback-Zugang mit **admin** und Password **password** hinterlegt ist.
- Nach dem Speichern wird der ESP32 kommentarlos neu gestartet.

### Client Modus

- Wenn die hinterlegten Daten stimmen, kann sich der ESP32 in das WLAN einwählen und läuft einen Initialisierungsprozess durch, indem sämtliche Komponenten geprüft werden, ob diese vorhanden sind und funktionieren. Dies sind
  - Netzwerk
  - LittleFS-Filesystem
  - WebServer
  - NTP (Zeitserver)
  - Logging-Ressourcen (bedingt gültigen CARD-Reader)
  - Temperatur-Sensorik
  - Modbus
  - Energiequellen

* Sämtliche Schritte werden am Display angezeigt und bei einem Fehler wird dies rot gekenntzeichnet.


## Verhalten/Reconnect

Da relativ viel Kommunikation anfällt, wird immer überprüft, ob eine WLAN-Verbindung noch valide ist und es wird gegebenenfalls ein Reconnect veranlasst. Sobald eine fehlerhafte Netzwerkverbindung auftritt, wird der Regler ausgeschaltet, da ja keine vernünftigen Daten mehr vorliegen.

- Bei der Erst-Inbetriebnahme wird das Flash mit Standard-Werten beschrieben. Das Programm überprüft zu diesem Zweck, ob es gültige Einträge findet. Falls keine vorhanden sind, werden die Default-Werte herangezogen. Diese können natürlich überschrieben werden.


[def]: ../src/devices/mqttTopics.cpp