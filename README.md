# vZEVVerwalterESP
HW: Ein espressif esp32s3 super mini

## Funktion
In einer vZEV ist es vorteilhaft für die Teilnehmer zu wissen, wann im vZEV ein Stromüberschuss vorhanden ist.
Teilnehmer können dann gezielt Stromverbraucher wie Waschmaschine, Tumbler, Staubsauger benutzen, um vom vergünstigten vZEV Tarif provitieren zu können

Der Sketch wartet auf eingehende httpPost Meldungen der vZEVTeilnehmerESP. 
Die Meldung enthält die aktuellen Leistungswerte Pi und Po sowie den aktuellen Stand der Energiezähler Ei und Eo in kW resp. kWh

## Voraussetzungen
Die Teilnehmer haben einen vZEVTeilnehmerESP am laufen.

Der Router, in dessen WLAN der vZEVVerwalterESP eingebunden ist, muss
- über eine öffentliche IP-Adresse erreichbar sein, z.B. mittels NoIP
- dem vZEVVerwalterESP eine statische IP zuweisen (.199)
- ein Port-Forewarding auf Port 60000 dieses ESP eingerichtet haben
- die Router-IP über die DynDns Einstellungen nachführen

## Ablauf
Eine eingehende Meldung führt die Leistungswerte des Teilnehmers in einer lokalen Tabelle nach. 
Die Leistungswerte aller Teilnehmer werden summiert.
Es wird eine Antwortmeldung gemäss dem summierten Leistungswert aufbereitet:
   `if (absBalance > 200) {`  
    `// Frequenz proportional zum Saldo: z.B. 1 kW (1000W) = 5 Hz, gedeckelt bei 10 Hz`  
    `freq = (int)(absBalance / 200.0);`  
    `if (freq > 10) freq = 10;`  
    `if (freq < 1) freq = 1;`  
  `} else {`  
    `freq = 1;`  
  `}`  

Im Response zum httpPost wird vorgegeben:
- welche LED (grün, rot) angesteuert werden soll
- in welcher Frequenz die LED blinken soll

Mit jeder Meldung eines Teilnehmers wird eine MQTT Meldung an eine Python Dash-App weitergeleitet für die Visualisierung auf einer Webseite

  

