# Content

Anleitung für das Flashen des Projekts (EnergieJunkies/Ohmpilot) mit Hilfe von PlatformIO

## Versionen

v0.9  Erste Version

## Fehler-Dokumentation

Auftretende Fehler oder seltsames Verhalten soll unter "Fehler" - wie im Readme beschrieben - in der entsprechenden Versionssektion dokumentiert werden. Nach der Behebung des Fehlers  wird die Version erhöht und steht im Default-Branch (main) zur Verfügung.

## Voraussetzungen /  PlatformIO als IDE / VsCode / PlugIns

- PlatformIO
  Das Plugin für VSCode sollte vorinstalliert sein und funktioniert an und für sich ganz gut. Problematisch ist, dass es ab und zu relativ selbstständig irgend etwas unternimmt und dies in einer unverständlichen Fehlermeldung endet.
- C/C++ Plugin
- Beautifier für Syntaxhilighting
- esp-idf (PlatformIO Plugin)
- git
- esp-idf (Ökosystem) [https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/index.html], wobei mittels esp-idf Plugin auf dieses Verzeichnis zu verweisen ist.

Das Projekt via Github clonen; PlattformIO wird die gesamte Toolchain des esp32 installieren; zusätzlich werden die Abhängigkeiten (Libs) aufgelöst und heruntergeladen. Dies kann - je nach Internetverbindung - schon eine Zeit dauern. PlattformIO installiert sämtliche Tools und abhängige Bibliotheken im Home-Verzeichnis.

**Hinweis**: PlatformIO ist in Phyton realisiert und benötigt daher eine lauffähige Version in der aktuellen Version.

## Implementierung

Der ESP32 läuft prinzipiell auf RTOS und kann auch in diesem Modus programmiert werden ([https://tutoduino.fr/en/discover-freertos-on-an-esp32-with-platformio/]()). Die Anzahl der verfügbaren Bibliotheken ist überschaubar, daher werden die meisten Projekte im "Arduino"-Modus betrieben. Man kann dann alle für Arduino geschriebenen Bibliotheken verwenden und auch die Programmstruktur ist analog aufgebaut (*setup() und loop()*). Da jeder Arduino-Bibliotheken erzeugen und veröffentlichen kann, gibt es keine Qualitätskontrolle. Prinzipiell kann C bzw. C++ eingesetzt werden, wobei aber bei bestimmten Objekten (z.B. String) Vorsicht geboten ist, da die dynamische Speicherverwaltung teilweise Probleme aufwirft, die dann zum Absturz des Programmes führen und es zu einem Neustart kommt. Im ungünstigen Fall kommt es zu einer Loop (Fehler, booten). Die Bibliotheken weisen teilweise eine geringe Qualität auf und können aufgrund auftretender Seiteneffekte zu Problemen führen. Das Hauptproblem ist jedoch die schleißige Toolchain, sodass beispielsweise ein Debugging fast nicht möglich ist. Die JTAG-Untersützung wird zwar in der Doku erwähnt, aber wie man dann tatsächlich einen JTAG-Debugger anschließt, ist ein gut gehütetes Geheimnis.  Dazu kommt die Vielfalt an esp32-Modellen mit teilweise falsch dokumentierter PIN-Belegung und einer Minimal-Dokumentation. Grundsätzlich ist der ESP32 ein reichlich ausgestatteter µController, der am besten mit RTOS betrieben wird - aber dann fallen alle Arduino-Libs weg.

Problematisch ist auch die Programmiersprache C mit der nicht vorhandenen Speicherverwaltung. Da es quasi keinen Debugger gibt, sucht man oft stundenlang einen Fehler, da nur der "Poor Man Debuger" in Form von printf zur Verfügung steht.

## Display Configuration

Das verwendete Display (lilygo-s3) wird über den SPI-Bus angesteuert und die entsprechende Bibliothek muss dafür konfiguriert werden. Ansonst bleibt es dunkel.
Der Config-File **_User_Setup_Select.h_** befindet sich im TFT*eSPI-Verzeichnis und hat hat innerhalb der Direktive \_USER_SETUP_LOADED* nur einen Eintrag in der Nähe von Zeile 134: _#include <User_Setups/Setup206_LilyGo_T_Display_S3.h> // For the LilyGo T-Display S3 based ESP32S3 with ST7789 170 x 320 TFT;_ ansonst ist alles auskommentiert.

[User_Setup_Select.h](./tft/User_Setup_Select.h)

## Temperatur-Sensorik

Es werden 2 Temperaturfühler eingesetzt, die beim/am Boiler anzubringen sind. Es wird der Mittelwert der zwei Fühler genommen. Normalerweise stehen extra Einführungslöcher bereit. Die eingesetzten Fühler arbeiten relativ genau und die gemessene Temperatur hängt natürlich vom Standort der Messung ab. Die gemessene Temperatur als Mittelwert wird im WebInterface angezeigt und ist abzugleichen mit der Temperaturanzeige des Boilers. Die Ausschaltwerte sind entsprechend anzupassen. Als "Hardware-Sicherung" wirkt der Temperaturregler am Boiler, der bei Erreichen der Temperatur ausschaltet.
Der eingesetzte Regler bzw. die Steuerung hat keine Informationen über diesen Temperaturregler und wenn dieser ausschaltet, wird - wenn die eingestellte Temperatur noch nicht erreicht wird - der Boiler trotzdem angesteuert. Im WebInterface werden dann die Phasen dann gegebenfalls als aktiv gekennzeichnet, obwohl die Heizung nicht mehr wirksam ist.

## Energiequellen (wer stellt die aktuellen Energiedaten zur Verfügung)
Dzt. werden 4 unterschiedliche Datenquellen zur Verfügung gestellt, die dann via platform.ini und setup im Client GUI einstell-und kofigurierbar sind. Es kan naturgemäß immer nur eine Energiequelle definiert werden.
mqttTopcis](./
- Amis Reader
- Fronius Solar Web API
- Huawei Modbus
- MQTT (z.B. Loxone stellt diese via MQTT zur Verfügung); die verwendeten Topics sind unter [mqttTopics.cpp][def] zu finden.ste

Die Auswertung hängt eng mit der gewählten Energiequelle zusammen, denn je mehr Daten zur Verfügung stehen, desto besser kann der Regler dann das System steuern.
Amis Reader stellt nur die aktuelle Einspeisung/Bezug vom öffentlichen Netzwerk zur Verfügung. Alle restlichen Energiequellen liefern zusätzliche Informationen über einen optionalen Akku (Laden/Entladen, Ladezustand), aktueller Verbrauch, Aufteilung zwischen Akku und öffentliches Netz usw. Damit wird auch das GUI relativ umfangreich, da es dann zusätzliche Aufgaben wie Miteinbeziehung der Wetterprognose, eine kleine KI zur Verbesserung der Prognose, Legionellenüberwachung, Verteilung der Heizperioden über eine einstellbare Periode, Überwachung des Leistungsbezuges (für künftige Netzgeldabrechnung), usw. 

## Flashen

Prinzipiell gibt es 2 unterschiedliche Wege, den ESP32 zu flashen bzw. dann die Log-Meldungen via serielle Kommunikaiton (UART) auszuwerten:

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
**Upload_port** und **Socket** muss entsprechend eingestellt werden



## Verschiedene Flash-Bereiche



Der ESP32 stellt intern ein FlashFilesystem (LittleFS) zur Verfügung, welche vom FlashSpeicher für das Programmimage getrennt ist und von diesem quasi "gemounted" werden kann. Das LittleFS-System wird in diesem Projekt für die Speicherung des WebClients (also der html-files und allen dazugehörigen Ressourcen) verwendet. Diese liegen im Projekt im Ordner "data".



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

**HINWEIS:** Falls ein schwerwiegender Fehler den ESP32 in einen undefinierten Zustand versetzt, wird dies in einem Stacktrace angezeigt und der ESP32 bootet neu. Dieser Stacktrace kann im OTA-Modus naturgemäß nicht angezeigt werden.

## Einstellen diversers Flags (z.B. Log-Level) in ***platformio.ini***

Diese Initialisierung-/Configdatei ist zentraler Bestandteil für das Laden von Bibliotheken und dem Compile-Vorgang, der u.a. durch diverse ***Defines*** gesteuert wird (bedingtes Compile). Im Sourcecode ist dann oftmals die ***ifdef*** Anweisung zu sehen, dass bestimmte Teile vom COmpile-Vorgang ein- bzw. ausschließt. Die wichtigsten Flags wären:

***Hinweis***: Das Define ist deaktiviert, wenn es einen anderen Namen hat, z.B. -DEJ1; platformIO sorgt sich dann um den Rest im Sourcecode, d.h. dieser Bereich wird dann vom COmpilevorgang automatisch ausgeschlossen.

- DUSE_ESP_IDF_LOG            # log system des esp nutzen
- DLOGFILE_SYS='"/logSYS.txt"'                    # Name des Logfiles am CardREader
- DTAG='"EJunkies"'                               # Tag für ESP Logging System
- DWEB=1 # Zusätzliche FUnktionalität für REST
- DCORS_DEBUG=1   # Debug der REST API
- DTEST_PID_WWWW1=1  # Test des Reglers, wobei dann die in der RestSchnittstelle unter Stammdaten eingegeben Daten nach dem Speichern übernommen werden
- DMQTT='"10.0.0.2"'   # falls man einen mqtt-Server nutzt
- -DMODBUS_VERBOSE=1 	# Modbus Kommunikation im Debug-Modus

  -DFRONIUS_IV=1		# Bei eineme Fronius WR: zusätzlich Verwendung des Solar API (http Protokoll), da mehr Infos dann zur Verfügung stehen (besonders wenn ein Akku verwendet wird)
- DWEATHER_API='"https://api.open-meteo.com"' # für künftige Versionen die URL der verwendeten meterologischen Daten
- -DINFLUX='"http://rantanplan-ethernet:8086"' # Datenaufzeichnung per Influx-DB, Attribute sind in influx.cpp zu finden.
- -DAMIS_READER_DEV=1 # Amis Reader Support - nur Siemens TD3511 Geräte  `<img src="./img/amis-02.jpg"  style="width:100px;"/>`; wenn Fronius und Amis-Reader aktiviert ist, hat Fronius den Vorzug; Wenn kein Fronius IV eingesetzt wird, hat man wesentlich weniger Daten zur Verfügung, da der Amis-Reader nur den Im-/Export zur Verfügung stellt.
- -DSHELLY=1  # Shelly Geräte einbinden, per REST-API ansteuern
- -DLOG_LEVEL_ESP=4 # LOG-Level (5 (LOG_VERBOSE) höchstes, 1 (LOG_DEBUG) niedrigstes
- Logfile: Es wird in der aktuellen Version von VSCode immer ein Logfile angelegt. Dies kann über die ``plattform.ini`` (monitor_filters =
  esp32_exception_decoder
  time
  log2file) gesteuert werden, wobei beispielsweise auch das Datum automatisch hinzugefügt wird. Der Logfile ist im Order "log" zu finden und es wird bei jedem Restart ein neuer Logfile angelegt. Die Formatierung der Logzeilen erfolgt per Makro im File ``debugConsole.h``.

## Dokumentation
Die [Dokumentation](../Documentation/html/index.html) wurde mittels doxygen & graphviz erstellt 

## Herunterladen per GIT

Das VSCode-Plugin ist relativ genau und funktioniert ohne Probleme. Für das erstmalige Herunterladen empfiehlt sich die console-basierte Methode per ``git clone https://github.com/htlWels/energyJunkies.git``
Sodann kann VSCode gestartet werden im ``energiejunkies``-Ordner. Hier kann es passieren, dass PlatformIO die Initialisierungsdatei nicht auf Anhieb findet. Es gibt hier den Button "Pick Folder" und dieser öffnet einen FileDialog. Dann sucht man unter ``projects/sware/`` den Ordner ``ohmPilotFronius``. Bei der Erstinstallation dauert es - je nach Internetanbindung - schon eine Zeit, bis PlatformIO fertig ist. PlatformIO ist via Python realisiert und braucht daher auch Ressourcen in Form von RAM.

## Compile/Flash

Zuerst muss das Projekt fehlerfrei übersetzt (kleines Häckchen in der unteren Menüleiste, neben dem kleinen Häuschen) werden können und ein Image für den esp32 erzeugt werden. Es kommen noch einige Warnings, aber die sind eher bedeutungslos und kommen größtenteils von den verwendeten Libs.

Nach dem Übersetzen kann nun mit dem Flash begonnen werden. Dazu ist folgendes zu beachten

- Der Energie-Harvester ist mit einer REST-Schnittstelle ausgestattet, wobei der Client im "data"-Ordner liegt. Dieser Ordner enthält alle notwendigen Ressourcen für die WWW-Anbindung und wird vom Client (Browser) geladen. Die REST-Schnittstelle steht immer zur Verfügung und MUSS extra geflasht werden.
- Dazu muss auf der linken Seite im VS-Code Editor das PlattformIO Symbol ausgewählt werden und dann in den "Project Tasks" das Projekt "lilygo-t-display-s3" ausgewählt werden. Unter "Plattform" sieht man dann die Menüpunkte "Build Filesystem Image" und "Upload Filesystem Image".
- Zuerst ist das FilesystemImage zu erstellen und dann zu flashen.
- Für die Ablage dieser Ressourcen wird das vom ESP-IF zur Verfügung gestellte Filesystem (LittlEfs) verwendet. Daher auch die Aufspaltung in 2 Flash-Vorgänge.
- Sodann kann das compilierte Image geflasht werden und der esp32 startet.

## Inbetriebnahme

Der E-Harvester speichert sich die Konfigurationsdaten im Flash-Speicher und die REST-Schnittstelle bedient sich dieser Daten und speichert dort diese auch wieder ab.

Es gibt da Stammdaten und Mobilitätsdaten und die Logfiles

- Stammdaten: Alles, was man für den Betrieb so braucht (ESSID, PID-Einstellungen, ....)
- Mobilitätsdaten: Ein Teil der Informationen wird über das kleine Display ausgegeben, die meisten werden per WWW zur Verfügung gestellt. Es sind Life-daten (die Daten werden per "WebSockets" aktualisiert)
- Logfiles: Es wird einiges mitprotokolliert und auf dem CardReader gespeichert. Diese Logfiles können via Browser heruntergeladen werden.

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

* Sämtliche Schritte werden am Display angezeigt und bei einem Fehler wird dies rot gekenntzeichnet.

## WebInterface

Das WebInterface ist mit VUE realisiert und die Kommunikation des Clients mit dem Server wird per

- Ajax (Stammdaten) und
- WebSockets (Aktuelle Daten)
  durchgeführt.

### Stammdaten

Wie schon erwähnt, wird die gesamte Konfiguration per WebInterface durchgeführt, wobei die Konfigurationsdaten wiederum in einem separaten Flashbereich abgespeichert werden. Es werden keine gesonderten Anforderungen an die Firewall gestellt, sämtlicher Traffic läuft - zumindest dzt - noch über Port 80. Die einzelnen Parameter sind selbst erklärend und müssen nach dem Updaten an den Server gesendet werden. Einige Parameter unterstützen ein "HotUpdate" und werden im laufenden Betrieb übernommen, andere wie beispielsweise Netzwerk-SSID bzw. Password führen zu einem Neustart.

## Aktuelle Daten

Je nach verfügbarem DatenInterface (Fronius oder AMIS-Reader, Akku) werden unterschiedliche Bewegungsdaten angezeigt bzw. auch aktualisiert.

## Verhalten/Reconnect

Da relativ viel Kommunikation anfällt, wird immer überprüft, ob eine WLAN-Verbindung noch valide ist und es wird gegebenenfalls ein Reconnect veranlasst. Sobald eine fehlerhafte Netzwerkverbindung auftritt, wird der Regler ausgeschaltet, da ja keine vernünftigen Daten mehr vorliegen.

- Bei der Erst-Inbetriebnahme wird das Flash mit Standard-Werten beschrieben. Das Programm überprüft zu diesem Zweck, ob es gültige Einträge findet. Falls keine vorhanden sind, werden die Default-Werte herangezogen. Diese können natürlich überschrieben werden.


[def]: ../src/devices/mqttTopics.cpp