// Diese Datei als "wlan_zugang.h" kopieren und die eigenen Daten eintragen.
// wlan_zugang.h steht in .gitignore und landet nicht auf GitHub.
#pragma once

// 1 = Pico W baut ein eigenes WLAN auf, der Laptop waehlt sich dort ein
// 0 = Pico W verbindet sich mit einem vorhandenen WLAN
#define WLAN_ACCESS_POINT 1

// Eigenes WLAN des Pico W (bei WLAN_ACCESS_POINT 1)
#define AP_NAME "Touch-Tastatur"
#define AP_PASSWORT "bitte-aendern"  // mindestens 8 Zeichen

// Vorhandenes WLAN (bei WLAN_ACCESS_POINT 0)
#define WLAN_NAME "MeinWLAN"
#define WLAN_PASSWORT "MeinPasswort"
