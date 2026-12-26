# Eine Sprache hinzufügen

1. Kopiere `en.inc` unter dem Sprachcode, etwa `fr.inc`. Trage in der ersten Zeile den Code und den Eigennamen ein, etwa `{"fr", "FRANCAIS", {`.
2. Übersetze pro Zeile den rechten Text. Der linke deutsche Text ist der Schlüssel und die Rückfallversion. Behalte Leerzeichen an den Rändern und Platzhalter wie `{0}` und `{1}` bei. Ihre Reihenfolge darf sich ändern.
3. Ergänze in `language.cpp` unter `#include "en.inc"` die Zeile `#include "fr.inc"`. Die Reihenfolge bestimmt die Auswahl im Menü. Spielstände sind sprachunabhängig. Die Einstellungen speichern den Code.
4. Prüfe mit `python tests/language_catalogs.py`, baue das Spiel neu und teste die Sprache im Menü. Die Kataloge sind in den Build eingebettet.

Die Pixelschrift zeigt druckbare ASCII-Zeichen und setzt Buchstaben in Großbuchstaben. Verwende etwa `UE` für `Ü`. Weitere Zeichensätze erfordern eine Erweiterung der Schrift und der Zeichenprüfung.

Neue Spieltexte kommen als `i18n::tr("KASERNE")` oder `i18n::format("HELD KEHRT IN {0} ZURUECK",{zeit})` in den Code und in jeden Katalog. Übersetze Tabelleneinträge beim Anzeigen, vor der Breitenmessung und vor dem Zeilenumbruch. Dateinamen, Spielstandkennungen, Tastennamen und eingegebene Adressen bleiben unverändert.
