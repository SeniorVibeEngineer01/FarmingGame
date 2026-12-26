# FarmingGame Devlog Studio

Lokaler Desktop-Editor für Gameplay-Devlogs und Promo-Videos. Ein Projekt erzeugt
ein Querformat (1920 × 1080) und ein Hochformat (1080 × 1920), jeweils als MP4
mit 60 Bildern pro Sekunde und geglätteten Kamerafahrten.

## Start unter Windows

1. Python 3.10+ mit Tkinter und ein vollständiger FFmpeg-Build mit drawtext,
   ASS/libass, libx264, AAC und dem concat-Demuxer bereitstellen. Das Studio findet FFmpeg über PATH oder
   als lokale Datei `tools/devlog-studio/bin/ffmpeg.exe` (Windows) bzw.
   `tools/devlog-studio/bin/ffmpeg` (Linux).
2. Im Hauptprojekt den aktuellen Desktop-Build erstellen:

   ```powershell
   cmake --preset windows-native
   cmake --build --preset windows-native
   ```

3. Das Studio starten:

   ```powershell
   py -3 tools/devlog-studio/app.py
   ```

   Alternativ `tools/devlog-studio/start.ps1` ausführen. Unter Linux kann das
   Studio mit `python3 tools/devlog-studio/app.py` gestartet werden, sofern
   Tkinter, FFmpeg und ein aktueller Linux-Spielbuild vorhanden sind.

## Ein Video erstellen

- Unter „Shorts & Musik“ kannst du den Video-Stil wählen. Ein neues Projekt
  nutzt den Social-Stil: 14 Sekunden Gameplay, Hook ab dem ersten Bild,
  Spielname, kurze Szenentexte und eine Abschlussfrage. Der klassische Stil
  behält die Titelkarte. Beide Formate werden in 60 FPS exportiert.
- „Hook-Idee“ erzeugt einen bearbeitbaren Einstieg passend zur ersten Szene.
  Unter „Schrift & Animation“ ist Smooth (Inter Bold mit transparenter
  Aufwärtsbewegung) der Standard. Außerdem stehen Pop (Barlow Condensed ExtraBold mit
  kurzen Textabschnitten und einem schnellen Größenimpuls), Cozy (Bree
  Serif mit sanftem Einfliegen) und Ruhig (statische Einblendung) zur Wahl.
  Die animierten Szenentexte betonen einzelne Wörter in Gold. Im Pop-Stil
  wechseln längere Szenentexte im Halbe-Sekunden-Takt zur eigenen Musik.
  „Post-Text kopieren“ kopiert den Spielnamen, die Szenentexte und passende
  Hashtags zur manuellen Veröffentlichung.
- Wähle Cozy, Adventure oder Chiptune, um automatisch eine eigene
  instrumentale Tonspur zu erzeugen. „Neue Melodie“ ändert den Seed und
  „Musik anhören“ öffnet eine WAV-Vorschau. Der Seed wird im Projekt gespeichert,
  die gleiche Tonspur läuft in beiden Videos. „Keine Musik“ deaktiviert die Musik.
- Unter „Szenen & Git“ die Git-Stände „Von“ und „Bis“ festlegen (z. B.
  `3d8697e^` und `HEAD`). „Einlesen“ schlägt Szenen anhand lokaler Git-Diffs,
  Dateipfade und Commit-Beschreibungen vor. Treffer und nicht zugeordnete
  Dateien stehen im Belegfeld. Der Katalog ist in `studio.py` definiert.
- Vorschläge übernehmen oder Szenen hinzufügen. Texte, Dauer (3–30 Sekunden)
  und Reihenfolge editieren. Die Vorschau enthält Schriftzüge und Musik
  passend zur Position der Szene im Video. Beide Seitenverhältnisse können
  einzeln angesehen werden.
- Projekt speichern und „Beide Videos exportieren“ wählen. Ein erfolgreicher
  Export speichert den Git-Endstand als Startpunkt für die nächste Ausgabe.

## Historische Git-Aufnahmen

„Welt-Devlog“ im Reiter „Szenen & Git“ erstellt eine englische Chronologie
aus dem gewählten Git-Endstand. Das Studio erkennt die ersten Perlin-Noise-Karten,
die isometrische Tile-Welt, die Auswahl als Terrain-Seed, das Flusssystem und
die animierten Gewässer anhand der tatsächlichen Versionsinhalte. Jeder Schritt
enthält die zugehörige Commit-ID. Im Szeneneditor lässt sich der Git-Stand auch
direkt ändern. Beim Export werden Revisionsnamen einmalig in Commit-IDs aufgelöst.
Ohne eigenen Git-Stand nutzt die Szene „Isometrisches Terrain“ den Git-Endstand
des Projekts; die übrigen Szenen verwenden den ausgewählten Spiel-Build.

Die Quellen werden per `git archive` in `history-cache/` ausgecheckt und
separat kompiliert. Der historische Aufnahmeadapter verwendet die originalen
Welt- und Terrain-Renderer sowie eine geglättete Kamera. Neuere Stände mit
dem 60-FPS-Aufnahmemodus können zusätzlich Lager, Sprünge und Schwimmen aus
dem jeweiligen Spiel-Build aufnehmen. Der aktuelle CMake-Spielbuild stellt
die SDL-Bibliothek für den Adapter bereit. Beim ersten Export werden die
historischen Capture-Builds erstellt, danach lassen sie sich wiederverwenden.
Der Juni-2026-Stand benötigt unter Windows eine explizite Umwandlung des
Perlin-Seeds in den ursprünglichen Seed-Datentyp. Diese Anpassung erfolgt
ausschließlich in einem generierten Header des Aufnahmeadapters.

„Code schreiben animieren“ zeigt das Editorfenster mit Dateireiter,
Zeilennummern und Platz für zwei Untertitelzeilen. Unter Windows öffnet
CLion LightEdit dafür eine eigene leere Datei. Die Aufnahme behält die
Fensterränder und die Statusleiste. Das Studio ersetzt den Titel und die
Tabnamen und setzt den Git-Ausschnitt im Video ein. Den Code führt es
nicht aus. Für diese Aufnahme brauchst du CLion und Pillow ab 11.2.1.
Mit `CLION_PATH` kannst du die EXE angeben.

Ohne CLion oder bei einem Aufnahmefehler verwendet das Studio den
integrierten Editor. Beide Ansichten färben C++ anhand des gesamten
Ausschnitts ein, bevor die Zeilen umbrechen und die Tippanimation beginnt.
Die Farben für Bezeichner beruhen auf ihrem Kontext im Ausschnitt.
Der Code bleibt im letzten Drittel des Einschubs stehen.

Die Weltchronologie wählt passende Ausschnitte pro Meilenstein automatisch.
Du kannst im Szeneneditor eine andere Datei, einen Suchtext und die Anzahl
der Quellcodezeilen wählen. Bei leerem Dateifeld ermittelt das Studio die
jüngste relevante C++-Änderung für die Szene.

Für den ursprünglichen Map-Stand kann „Ansicht der Weltkarte“ auch die
gespeicherten Perlin-Höhenwerte, die Einfärbung anhand der Geländegrenzen
oder eine Übersicht mit vergrößertem Kartenausschnitt zeigen. Optionale
`subtitles`-Zeitmarken in der Projektdatei enthalten Startzeit, Endzeit und
Text relativ zur Szene und bleiben auch während der Code-Aufnahme sichtbar.
Sind zeitgesteuerte Untertitel vorhanden, entfallen die zusätzlichen
Hook-, Szenen- und CTA-Schriftzüge im gesamten Video. Überlappende
Untertitel-Zeitmarken werden zugunsten des neueren Texts gekürzt.
Smooth lässt Untertitel in bis zu 200 ms von unten einfliegen und
bremst zum Ende hin ab. Kurze Einblendungen unter 400 ms verzichten
auf den Versatz. Beim Szenenschnitt bleibt eine fortlaufende Phrase
an ihrer Position. Cozy bewegt sich langsamer, Pop betont den Einstieg
über die Schriftgröße und Ruhig bleibt unbewegt.

## Lokales englisches Voiceover

Im Reiter „Voiceover“ das Modell auswählen, gegebenenfalls einmalig installieren
und „Voiceover in Videos verwenden“ aktivieren. Szenen und Git-Vorschläge
enthalten englische Sprechtextideen. „Stimme anhören“ erzeugt eine Vorschau,
„WAV speichern“ exportiert den Laut oder Satz auch einzeln. Der Sprechtext und
die gewünschte Dauer gehören jeweils zur Szene, der Seed zum Projekt.
Die Musik wird automatisch während des Voiceovers abgesenkt. Beide Videoformate
verwenden dieselbe Sprachaufnahme. Bei einem zu langen Text die Szene verlängern
oder den Text kürzen.

Mit „Durchgehender Kommentar aus allen Sprechtexten“ entsteht eine gemeinsame
Sprachaufnahme. Der standardmäßige Sprechstil „Natürlich · spontaner Kommentar“
weist Drama 3 zu einer improvisierten, gesprächigen Darbietung mit sanftem
Einstieg, wechselndem Tempo und kleinen Denkpausen an, übernimmt die
natürliche Sprechdauer und erhält leise Atemgeräusche und Lautstärkeunterschiede.
Freie Zeit wird mit Musik gefüllt.
Der Welt-Devlog verwendet dieses Verfahren mit Drama 3 und einem einzelnen
Kicherlaut zum Abschluss. „Ausdrucksstark · Reaktionen“ erlaubt stärker
variable Darbietung und eine Anpassung an die Videodauer. Für zeitgenaue
einzelne Reaktionen, Sprechdauern und Meme-Effekte kannst du auf szenenweises
Voiceover umschalten.

- **Chatterbox Turbo** (350 Mio. Parameter, MIT) verwendet die offizielle
  quantisierte ONNX-Fassung und läuft auf der CPU. Der einmalige Modelldownload
  umfasst rund 730 MB. Englische Emotionslaute werden direkt generiert, etwa
  `[laugh]`, `[chuckle]`, `[gasp]`, `[sigh]` und `[groan]`. Die mitgelieferte
  Standard-Referenzstimme stammt aus dem MIT-lizenzierten ONNX-Community-Modell.
  [Modell und Lizenz](https://huggingface.co/ResembleAI/chatterbox-turbo-ONNX),
  [Referenzstimme](https://huggingface.co/onnx-community/chatterbox-ONNX).
- **Dia 1.6B** (Apache 2.0) verwendet die englische 0626-Version über Transformers
  mit CUDA und FP16. Es benötigt eine geeignete NVIDIA-GPU und hat einen
  einmaligen Download von ca. 6,8 GB für Modelle und ca. 3,3 GB für PyTorch/CUDA.
  Dia interpretiert zusätzlich `(screams)` und Dialoge mit `[S1]` und `[S2]`.
  [Modellkarte und Lizenz](https://huggingface.co/nari-labs/Dia-1.6B-0626).
- **Fish Audio Drama 3** (35B, davon ca. 3B aktiv pro Token) verwendet
  Q4_K_M-GGUF und einen Q8-Audio-Encoder/Decoder (zusammen 22,7 GB) mit llama.cpp.
  Unter Windows wird die CUDA-Laufzeit eingerichtet; ein Teil der
  Expertengewichte verbleibt im Arbeitsspeicher. Für die RTX 4070 SUPER
  sind 12 GB VRAM und 32 GB RAM vorgesehen. Drama 3 versteht Reaktionen
  wie `[laughs]`, `[sighs]` und `[screams]`. Unter „Drama-3-Stimme“
  lassen sich Eric (heller), Fenrir (lebhaft) und Michael (tiefer) als
  synthetische Kokoro-Referenzen oder „Streamer · echte Referenz“ auswählen.
  Drama 3 mit der Streamer-Stimme ist die Voreinstellung für neue Projekte.
  Letztere verwendet eine 9 Sekunden lange englische Aufnahme aus der
  AlephTTS-Sprachsammlung (CC0, vom Sprecher selbst für Sprachsynthese
  veröffentlicht). Die Kennzeichnung als KI-generiertes Voiceover steht
  im MP4-Kommentar und beim Kopieren des Post-Texts für diese Stimme.
  Der Sprecher bittet darum, die synthetische Sprache auch bei der
  Veröffentlichung zu kennzeichnen.
  Die Fish Audio Community
  License gestattet kommerzielle Nutzung unter 500.000 USD Gesamtjahresumsatz
  und weiteren Lizenzbedingungen.
  [GGUF-Modell](https://huggingface.co/ggml-org/drama-3-GGUF),
  [Referenz-Encoder](https://huggingface.co/vladshup/drama3-apex-gguf),
  [Kokoro-Referenzen](https://huggingface.co/onnx-community/Kokoro-82M-v1.0-ONNX),
  [AlephTTS-Sprachsammlung](https://huggingface.co/datasets/alejandro-hp/AlephTTS-data),
  [Lizenz](https://huggingface.co/fishaudio/drama-3/blob/main/LICENSE).

`he he he` erzeugt einen Kicherlaut. Ein langes `Ahhhhhhhhh!` wird als
ausgedehnte Vokalisation behandelt und erhält anhand der Buchstabenanzahl
eine Dauer. Die explizite Sprechdauer überschreibt diesen Wert. Zur Streckung
bleibt die Tonhöhe erhalten. Ein neuer Seed variiert die Darbietung, und die
Vorschau lässt sich vor dem Export beliebig prüfen.

Für Drama 3 lassen sich zusätzlich „Leise einatmen“ (`[soft breath]`)
und „Kurze Denkpause“ (`[short pause]`) gezielt im Sprechtext einfügen.
Kleine Wiederholungen und vereinzelte Füllwörter können an den Stellen
stehen, an denen ein Mensch kurz nachdenken würde, etwa
`So, this... this whole map started as numbers. [soft breath] I used Perlin noise.`
Füllwörter und Wiederholungen gehören in den Sprechtext. Nach einer neuen
Sprachaufnahme lassen sich die Zeitmarken der Untertitel anpassen. Forschung
zu spontaner Sprachsynthese untersucht insbesondere die Position von Füllwörtern
und die Koordination von Atmung und Sprechtempo.
[Drama-3-Regie](https://docs.fish.audio/features/text-to-speech/drama-3),
[Filled Pauses](https://arxiv.org/abs/2210.07559),
[Breathing and speech planning](https://people.kth.se/~ghe/pubs/pdf/szekely2020breathing.pdf).

„Meme-Übersteuerung“ ist pro Szene einstellbar. Bei 0 % klingt die Stimme
wie gewohnt, „Meme“ (65 %) erzeugt den übersteuerten TikTok-Mikrofonklang
und „Extrem“ (100 %) verstärkt den Effekt. Bass, schnelle Kompression und
absichtliches Clipping werden lokal berechnet. Ein begrenzter Ausgangspegel
hält die Verzerrung auch im Video kontrollierbar. Der Effekt wird auf die
bereits generierte Stimme angewendet und ist mit allen Modellen kombinierbar.
Für einen überzeichneten Schrei in Dia oder Drama 3 `[scream]` eingeben, den Regler einstellen
und „Stimme anhören“ wählen. Ein alleinstehender Schrei dauert automatisch
bis zu 2,5 Sekunden. Die gewünschte Sprechdauer kann ihn verlängern.
Der FFmpeg-Build muss `asoftclip` unterstützen.

Für die Sprachmodelle eignet sich Python 3.10–3.13. Die Inferenz läuft
vollständig lokal in getrennten Python-Umgebungen bzw. mit llama.cpp. Die
heruntergeladenen Modellgewichte und der Cache liegen in `voice-runtime/`
und werden nicht eingecheckt. Bei normalen Generierungen findet kein
Netzwerkzugriff statt. Die einmalige Installation kann auch außerhalb des
Studios gestartet werden, unter Windows zum Beispiel mit

```powershell
py -3 tools/devlog-studio/voice_install.py chatterbox
py -3 tools/devlog-studio/voice_install.py dia
py -3 tools/devlog-studio/voice_install.py drama
```

Ältere Projekte haben das Voiceover standardmäßig deaktiviert. Die Stimme
bleibt auch verwendbar, wenn die Hintergrundmusik ausgeschaltet ist.

Szenen mit einem Git-Stand werden aus dem entsprechenden archivierten Quellcode
aufgenommen. Für aktuelle Gameplay-Aufnahmen bei Bedarf zuerst das Spiel neu bauen.
`example.json` enthält eine fertige Social-Short-Vorlage. Ältere Projekte
öffnen sich mit ihren ursprünglichen Einstellungen.

## Rezept für Shorts, TikTok und Reels

Als Startpunkt für FarmingGame eignen sich 12–20 Sekunden mit einem
sichtbaren Gameplay-Moment im ersten Bild. Dann folgt ein konkretes Detail
oder eine Mini-Geschichte, abgeschlossen mit einer kurzen Frage oder einem
Aufruf. Teste unterschiedliche Einstiege und Längen mit deiner Zielgruppe.

- YouTube bewertet unter anderem, ob ein Short angesehen oder weggewischt
  wird, wie lange Zuschauer bleiben und ob sie das Video mögen. Der Einstieg
  sollte unmittelbar zeigen, warum sich das Anschauen lohnt.
  [YouTube Shorts – Empfehlungen](https://support.google.com/youtube/answer/11914225/)
  und [YouTube – Gespräch zum Einstieg](https://blog.youtube/creator-and-artist-stories/youtube-shorts-deep-dive/).
- TikTok berücksichtigt insbesondere vollständige Wiedergaben, Überspringen,
  Interaktionen und Wiedergabezeit. Die Struktur aus Einstieg, Hauptteil und
  Abschluss sowie lesbare Texte und Audio sind Ausgangspunkte aus den
  Empfehlungen für Werbeclips.
  [TikTok – Empfehlungen](https://support.tiktok.com/en/using-tiktok/exploring-videos/how-tiktok-recommends-content)
  und [TikTok – Creative Best Practices](https://ads.tiktok.com/resources/help/article/creative-best-practices).
- Für Instagram liefert der 9:16-Export eigene Inhalte mit Schriftzügen im
  oberen mittleren Bildbereich, frei von den üblichen unteren und rechten
  Bedienelementen. Trial Reels ermöglichen Tests mit Nicht-Followern.
  [Meta – Reels-Videoanzeigen](https://secure.facebook.com/business/ads/facebook-instagram-reels-ads/)
  und [Meta – Trial Reels](https://about.fb.com/news/2024/12/trial-reels-try-content-non-followers-first-see-what-perfoms-best/).
- Bei Indie-Spielen sollten Clips ohne vorheriges Wissen verständlich sein
  und das Spiel namentlich erkennbar machen.
  [How To Market A Game – Indie-Game-Fallstudie](https://howtomarketagame.com/2022/02/07/seven-great-tips-for-marketing-your-indie-game-on-tiktok/).

### Beobachtungen aus Beispielvideos

- **Smooth Style Captions**: Matt Loui verwendet Inter Bold, eine dezente
  Aufwärtsbewegung und eine animierte Deckkraft für seine minimalistische
  Untertitelgestaltung. Der Smooth-Stil übernimmt diese Gestaltung mit
  kurzen, an die Sprechdauer angepassten Einblendungen.
  [Video-Tutorial](https://www.youtube.com/watch?v=YddyvmAFxnY).
- **Woodo – Then vs Now** (0–2,5 s): kräftige Serifenschrift, ein
  schrittweise aufgebauter Einstieg und goldene Hervorhebung beim
  Vorher-Nachher-Wechsel um 1,5 s. Danach folgen längere freigehaltene
  Nahaufnahmen; der Spielname und der Aufruf stehen am Ende.
  [Originalclip auf TikTok](https://www.tiktok.com/@woodo_game/video/7608428501615725827).
- **Eye of the Match** (0–10 s): wenige Wörter pro Einblendung, weißer Text
  mit dunkler Kontur und ein gelb betontes Wort. Die Position bleibt
  weitgehend gleich, während das Gameplay wechselt.
  [Indiegoat – Video-Portfolio](https://www.indiegoat.com/).
- **Capybara Go!** (2,6–3,4 s): sehr kräftige kompakte Großbuchstaben mit
  wechselnden Akzentfarben. Beim Wortwechsel gibt es einen kurzen
  Bewegungseffekt, danach steht das Wort scharf und ruhig.
  [CreatedByJace – Fallstudie und Video](https://createdbyjace.com/work/capybara-go-ugc-ad/).
- **Schrödinger’s Cat Burglar** (1–10 s): kompakte Großbuchstaben mit
  farbiger Hervorhebung des jeweils betonten Wortes; die eigentliche
  Spielaktion bleibt sichtbar.
  [Originalclip auf TikTok](https://www.tiktok.com/@_abandonedsheep/video/7585032457666219284).
- **Over the Hill** (0–9 s): ein dauerhaft sichtbarer, zweizeiliger
  emotionaler Einstieg mit schlichter Schrift; die Spielaufnahmen liefern
  die Dynamik.
  [Indiegoat – Video-Portfolio](https://www.indiegoat.com/).

Diese verschiedenen Gestaltungsansätze lassen sich testen, ohne Kamera und
Gameplay künstlich zu beschleunigen. Die mitgelieferten Schriften sind
[Inter](https://rsms.me/inter/),
[Barlow Condensed](https://github.com/google/fonts/tree/main/ofl/barlowcondensed)
und [Bree Serif](https://github.com/google/fonts/tree/main/ofl/breeserif).
Die zugehörigen SIL-Open-Font-Lizenzen liegen in `fonts/`.

### Musik

Die Tonspur entsteht aus prozedural erzeugten Noten, synthetischen
Instrumenten und Schlagzeugwellen, ohne importierte Songs, Aufnahmen oder
Samples. Stil und Seed stehen im Projekt und in den MP4-Metadaten. Das
vermeidet die üblichen Abhängigkeiten von Plattform-Musikkatalogen, die für
kommerzielle Nutzung und plattformübergreifende Veröffentlichung
eingeschränkt sein können. Automatisierte Urheberrechts-Claims lassen sich
damit nicht mit Sicherheit ausschließen.
[GEMA – Musik auf TikTok](https://www.gema.de/en/w/help/users/use-music/social-media-websites/tiktoks-non-commercial-and-commercial)
und [YouTube – Content-ID-Claims](https://support.google.com/youtube/answer/6013276).

Der Aufnahmemodus verwendet temporär rohe RGBA-Bilder (etwa 15 GB bei
30 Sekunden pro Szene) und benötigt entsprechenden freien Speicherplatz.
Das Studio bereinigt seine temporären Dateien nach Export oder Abbruch.
Eine Aufnahme kann auch direkt über die Spiel-CLI erfolgen:

```text
FarmingGame --capture-scene swim 1080 1920 300 clip.rgba 60
```

Szenenkennungen: `world`, `camp`, `jump`, `swim`. Das Spiel schreibt
RGBA32-Bilder zeilenweise bei 30 oder 60 fps (Standard: 30). Die CLI
unterstützt Aufnahmen von 3–30 Sekunden.

Die Studio-Tests lassen sich mit `python3 tools/devlog-studio/test_studio.py`
(Windows: `py -3 tools/devlog-studio/test_studio.py`) ausführen.
