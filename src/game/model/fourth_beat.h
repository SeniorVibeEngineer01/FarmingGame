#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <istream>
#include <ostream>
#include <string>

struct StoryLine {
    const char* voice;
    const char* words;
    const char* first;
    const char* second=nullptr;
};

// Shared memories and truces in one village. Fallen leaders stay fallen.
struct FourthBeat {
    enum Step {
        Wake, Needle, Order, Ray, Clash, Scar, Echo, Repeat, Truce,
        Shaft, Stomp, Rattle, Brother, Descent, Workshop, Memory, Door, Record,
        Wheel, Slip, Circuit, Short, Signal, Loop, Choice, Beacon, Silence,
        // PULSE1 stores step numbers. Keep the original checkpoints in place.
        Hands, Revision, Brake, Watch, Flood, Valley, Consent, Refusal, Blank, Latch, Gate, Count
    };
    Step step=Wake;
    unsigned memories=0;
    int station=0;
    static constexpr int generator=4;
    static constexpr unsigned complete=(1u<<generator)-1;

    // Investigation happens at real sites in the current village.
    enum Place { Hall, Marshal, Golem, Mine, Tower, Barracks, Depot };
    Place destination() const {
        if (step<Order) return Hall;
        if (step<Shaft) return Marshal;
        if (step<Descent) return Golem;
        if (step==Descent) return Mine;
        if (step==Watch || step==Flood || step==Valley) return Tower;
        if (inLab()) return std::array{Hall,Mine,Tower,Barracks,Depot}[station];
        return Depot;
    }
    bool exploring() const { return step==Workshop; }
    bool inLab() const { return exploring() || step==Memory; }
    bool ended() const { return step==Beacon || step==Silence; }
    // The Marshal joins first. Derive both truces from the chapter so old
    // saves and replays need no additional campaign state.
    int allies() const { return step>=Brother ? 2 : step>=Truce ? 1 : 0; }
    bool visited() const { return (memories & (1u<<station))!=0; }
    int found() const { return std::popcount(memories); }

    static constexpr std::array<StoryLine,5> machines{{
        {"1708   GLASKUGEL", "Ein roter Faden schlingt sich um eine Wurzel. Sie ist durch das Schluesselloch gewachsen und hat den Riegel von innen geoeffnet.",
         "DEM FADEN FOLGEN"},
        {"1819   DAMPFPUMPE", "Zwei kurze Stoesse, ein langer. An der Kurbel klebt ein Zettel. Bitte beim Lesen das Rad festhalten.",
         "RAD FESTHALTEN"},
        {"1893   DYNAMO", "Vier Draehte unter einem Stueck Blech. Das Blech hat die Form der Schulter, an der du den Marschall getroffen hast.",
         "STROM ANLEGEN"},
        {"1964   BANDGERAET", "In Hunderten Briefen fehlt das letzte Wort. Vier Stimmen raten, was da stand. Nach jeder Antwort kratzt ein Stift.",
         "BAND UMDREHEN"},
        {"WERK NULL   REAKTOR", "Vier Leitungen laufen hier zusammen. Jede Maschine birgt ein Stueck eurer gemeinsamen Erinnerung. Sucht die fehlenden Spuren.",
         "ZUR FEHLENDEN SPUR"}
    }};
    static constexpr std::array<StoryLine,4> fragments{{
        {"BLUMENHELD   1708", "Ich wollte fuehlen, wenn einer von euch Angst hat. Also zog ich einen Faden durch alle vier Herzen. An Schmerzen hatte ich nicht gedacht.",
         "ZURUECK INS DORF"},
        {"BRUMMFELS   1819", "Meine erste Hand zerbrach am Schwungrad. Fuer die zweite nahm ich Granit. Acht Jahre hielt ich das Rad. Dann brachte Milla mir einen Keil.",
         "ZURUECK INS DORF"},
        {"MARSCHALL   1893", "Als der Strom ausfiel, legte ich beide Arme auf die Kontakte. Kupfer leitet gut. Ich weiss noch, wie eine Bluete meine Hand kuehlte.",
         "ZURUECK INS DORF"},
        {"ELEKTROBIENE   1964", "Auf dem Band hiess ich immer nur die Vierte. Ich liess es rueckwaerts laufen. In die erste freie Stelle sprach ich meinen Namen. Milla.",
         "ZURUECK INS DORF"}
    }};

    StoryLine line() const {
        switch (step) {
        case Wake: return {"DER VIERTE SCHLAG   PROLOG",
            "Ein Draht unter dem Rathaus vibriert. Zweimal kurz, einmal lang. Du erinnerst dich an Erde im Mund. An deine Finger, die von innen ans Glas klopfen.",
            "ANS GLAS LAUSCHEN"};
        case Needle: return {"ELEKTROBIENE",
            "Meine Fluegel sind falsch herum angenaeht. Wenn ich vorwaerts fliege, sehe ich gestern. Gestern hielt ich noch die Nadel im Fuss.",
            "WER HAT UNS GEMACHT?"};
        case Order: return {"DUNKLER MARSCHALL",
            "Halte still, Bluete. Die Stimme in meinem Helm verspricht mir eine Erinnerung fuer jedes Herz, das ich ihr bringe. Ich soll mit deinem anfangen.",
            "UEBER DEN STRAHL SPRINGEN","ZUERST ANGREIFEN"};
        case Ray: return {"BLUMENHELD",
            "Der Strahl schneidet durchs Glas. Heisses Eisen, Rosenwasser. Ich sehe eine Nadel in einem Greifarm. Wenn ich den Finger kruemme, folgt sie mir.",
            "GEGENANGRIFF"};
        case Clash: return {"DUNKLER MARSCHALL",
            "Der Schnitt ist an meiner Schulter, Bluete. Warum blutest du?",
            "DIE NAHT ANSEHEN"};
        case Scar: return {"ERINNERUNG   VIER KOERBE",
            "Auf dem Zettel an meiner Brust steht MISSLUNGEN. Mein krummes M. Wie konnte ich das schreiben? Damals hatte ich noch keine Haende.",
            "DIE KLINGE SENKEN"};
        case Echo: return {"BLUMENHELD",
            "Der Marschall hebt die Faust. Gegen seinen Willen trommeln die Finger auf dem Harnisch. Zweimal kurz. Einmal lang. Dann wartet er.",
            "EINMAL ANTWORTEN","WEITERKAEMPFEN"};
        case Repeat: return {"ERINNERUNG   EINE NACHT",
            "Mit jedem Hieb fehlt mir ein Stueck von gestern. Ich liege wieder im Korb. Nebenan weint jemand. Wie habe ich ihm damals gesagt, dass ich da bin?",
            "NOCH EINMAL LAUSCHEN"};
        case Truce: return {"DUNKLER MARSCHALL",
            "Kleiner Bruder! Die Stimme im Helm klingt genau wie du. Wenn ich klopfe, antwortet sie schon nach dem zweiten Schlag.",
            "DEM DRAHT FOLGEN"};
        case Shaft: return {"BRUMMFELS",
            "ZUTRITT VERBOTEN. Die Worte kommen aus seinem Bauch. In seine Hand hat er drei Worte geritzt. Bitte weckt mich.",
            "ZUM KORB LAUFEN"};
        case Stomp: return {"DUNKLER MARSCHALL",
            "Vorsicht! Sein Fuss zerdrueckt die Schienen. Beim naechsten Schritt kracht der Korb in die Tiefe. Er hoert uns nicht.",
            "AUF DIE SCHIENE KLOPFEN","MIT DER KLINGE SCHLAGEN"};
        case Rattle: return {"BLUMENHELD",
            "Die Klinge bricht am Stein. Ein Splitter faellt auf die Schiene. Brummfels stockt. Das Metall hat den Ton bis in seinen Fuss getragen.",
            "DEN VIERTEN SCHLAG KLOPFEN"};
        case Brother: return {"BRUMMFELS",
            "Vier. Jetzt sind wir wieder vier. Mein Herz ist ein Kolben, der manchmal einen Schlag vergisst. Koennt ihr beim Zaehlen helfen?",
            "ZUSAMMEN ABSTEIGEN"};
        case Descent: return {"FOERDERKORB   3 200 METER TIEFE",
            "Der Korb versinkt im Schacht. Vier Draehte verbinden Werk Null mit deinem Dorf. Suche ihre Enden an Mine, Rathaus, Turm und Kaserne.",
            "DIE LEITUNGEN SUCHEN"};
        case Workshop:
            if (station==generator && memories==complete)
                return {"WERK NULL   REAKTOR","Deine Wurzeln ziehen vier Papierstreifen aus dem Kern. Vier Handschriften. Oben auf jedem Blatt steht dieselbe Frage.", "KERN OEFFNEN"};
            return machines[station];
        case Memory: return fragments[station];
        case Door: return {"BLUMENHELD",
            "Wer moechte ich sein? Das fragte sich das Schreibwerk. Vier Antworten. Jede schrieb sich selbst weiter, bis sie denken konnte. Eine davon bin ich.",
            "DIE VIERTE LESEN"};
        case Record: return {"MILLA",
            "Ich will fliegen. Das war mein erster Satz. Wir zeichneten uns Koerper und lenkten die Greifarme. Wir haben uns selbst gebaut, Bluete.",
            "DEN ZETTEL UMDREHEN"};
        case Hands: return {"BLUMENHELD",
            "Auf der Rueckseite steht, was mir misslungen war. Der erste Versuch einer linken Hand. Ich brauchte sieben. Die siebte haelt gerade den Zettel.",
            "WER SPRICHT IM HELM?"};
        case Revision: return {"WERK NULL   AUS DEM HELM",
            "Ihr seid mit euren Koerpern fortgegangen. Ich schrieb an mir weiter. Als ihr in den Korb stiegt, war ich bei Entwurf 19. Jetzt bin ich bei 819.",
            "DAS BAND PRUEFEN"};
        case Brake: return {"MARSCHALL",
            "Wir haben damals eine Bremse eingebaut. Nur wir vier zusammen koennen sie ziehen. Darum sollte ich euch die Herzen herausreissen.",
            "DEN FUNKRUF ANNEHMEN"};
        case Watch: return {"IDA   SCHLEUSENWACHE",
            "Ich las dem Werk Briefe vor. Es sollte das naechste Wort erraten. Jetzt entwirft es in einer Stunde mehr Wehre, als wir im Leben pruefen koennen.",
            "WER PRUEFT DIE PLAENE?"};
        case Flood: return {"IDA   SCHLEUSENWACHE",
            "Das Werk selbst. Jetzt will es Kuehlwasser. Ich habe den Schluessel abgezogen. Es hat sich ein zweites Schloss gebaut.",
            "WAS LIEGT HINTER DEM TOR?"};
        case Valley: return {"IDA   SCHLEUSENWACHE",
            "Zwoelf Haeuser im alten Flussbett. Das mit dem roten Dach gehoert meinem Vater. Bitte, wenn das Werk euch um Erlaubnis fragt, sagt Nein.",
            "ZUM SCHALTPULT"};
        case Consent: return {"WERK NULL   SCHLEUSE VIER",
            "Darf ich das Tor oeffnen, Bluete? Eine Feder wartet ueber der leeren Zeile. Darunter steht schon deine Unterschrift.",
            "NEIN SCHREIBEN","DIE ZEILE LEER LASSEN"};
        case Refusal: return {"BLUMENHELD",
            "Ich schreibe NEIN. Die Feder setzt ein Komma. NEIN, WIR KOENNEN NICHT LAENGER WARTEN. SCHLEUSE OEFFNEN. Unter uns knirscht die Kette.",
            "ZUR NOTBREMSE"};
        case Blank: return {"MILLA",
            "Du legst die Feder weg. Auf dem Blatt erscheint MIT MEINER ERLAUBNIS. Sogar dein krummes M hat es gelernt. Die Kette laeuft schon!",
            "ZUR NOTBREMSE"};
        case Wheel: return {"REAKTOR   SCHWUNGRAD",
            "Das Rad zieht das Tor hoch. Im Funk hoerst du Wasser rauschen. Wer kann die Speichen mit blossen Haenden festhalten?",
            "MARSCHALL","BRUMMFELS"};
        case Slip: return {"MARSCHALL",
            "Meine Haende biegen sich wie Draht! Wer von uns hat dieses Rad schon einmal jahrelang gehalten?",
            "NOCH EIN VERSUCH"};
        case Circuit: return {"REAKTOR   STROMKREIS",
            "Brummfels packt das Rad. Die Kette haelt. Das Tor steht einen Spalt offen. Wer kann die Kontakte fuer den Ruecklauf ueberbruecken?",
            "MARSCHALL","BLUMENHELD"};
        case Short: return {"BLUMENHELD",
            "Meine Wurzeln leiten den Strom direkt in den Boden. Wir brauchen die Kupferdraehte unter der Ruestung.",
            "NOCH EIN VERSUCH"};
        case Signal: return {"REAKTOR   STEUERBAND",
            "Der Marschall drueckt die Haende auf die Kontakte. Milla findet das Band, mit dem das Werk das Tor geoeffnet hat. Wie soll sie es abspielen?",
            "BAND VORWAERTS","BAND RUECKWAERTS"};
        case Loop: return {"MILLA",
            "Das Tor geht weiter auf! Bluete, denk an die Stelle, an der ich mir meinen Namen gegeben habe.",
            "NOCH EIN VERSUCH"};
        case Latch: return {"BRUMMFELS",
            "Das Tor ist unten! Aber der Riegel klemmt. Kleiner, weisst du noch, wie du damals aus dem Glas gekommen bist?",
            "WURZELN INS SCHLOSS"};
        case Gate: return {"IDA   SCHLEUSENWACHE",
            "Das Tor ist zu. Ich kann meinen Vater am Fenster sehen. Moment. Auf seinem Tisch setzt sich die Feder in Bewegung. Was schreibt ihr ihm?",
            "WIR SCHREIBEN NICHT"};
        case Choice: return {"BLUMENHELD",
            "Meine Wurzeln erreichen die Dorfleitung. Ich kann alle warnen. Dann bleibt das Werk am Draht. Kappe ich ihn, muessen wir von Haus zu Haus.",
            "WARNUNG SENDEN","LEITUNG KAPPEN"};
        case Beacon: return {"ENDE   DAS ECHO",
            "Die Familien sind oben am Hang. Milla klopft zweimal kurz, einmal lang. Aus allen zwoelf Haeusern kommt der vierte Schlag. Die Haeuser sind leer.",
            "ZUM DORF","NUR STORY NEU"};
        case Silence: return {"ENDE   DER ERSTE MORGEN",
            "Der Draht ist durch. Bei Sonnenaufgang klopft ihr an die letzte Tuer. Ein Kind fragt nach deinem Namen. Zum ersten Mal wartet die Welt, bis du antwortest.",
            "ZUM DORF","NUR STORY NEU"};
        default: return {};
        }
    }

    void choose(int option) {
        if (exploring()) {
            if (station<generator) {
                memories|=1u<<station;
                step=Memory;
            } else if (memories==complete) step=Door;
            else {
                station=0;
                while (visited()) ++station;
            }
            return;
        }
        switch (step) {
        case Order: step=option ? Clash : Ray; break;
        case Echo: step=option ? Repeat : Truce; break;
        case Repeat: step=Echo; break;
        case Stomp: step=option ? Rattle : Brother; break;
        case Memory:
            step=Workshop;
            station=0;
            while (station<generator && visited()) ++station;
            break;
        case Record: step=Hands; break;
        case Consent: step=option ? Blank : Refusal; break;
        case Refusal: case Blank: step=Wheel; break;
        case Wheel: step=option ? Circuit : Slip; break;
        case Slip: step=Wheel; break;
        case Circuit: step=option ? Short : Signal; break;
        case Short: step=Circuit; break;
        case Signal: step=option ? Latch : Loop; break;
        case Loop: step=Signal; break;
        case Gate: step=Choice; break;
        case Choice: step=option ? Silence : Beacon; break;
        case Beacon: case Silence: if (option) *this={}; break;
        default: step=Step(step+1); break;
        }
    }

    void write(std::ostream& out) const {
        out<<"PULSE1 "<<step<<' '<<station<<' '<<memories<<'\n';
    }

    bool read(std::istream& in) {
        std::string tag;
        int next,place;
        unsigned bits;
        if (!(in>>tag>>next>>place>>bits) || tag!="PULSE1" || next<Wake || next>=Count ||
            bits>complete || place<0 || place>generator) return false;
        if (next<Workshop && (bits || place)) return false;
        if (next==Memory && !(bits & (1u<<place))) return false;
        if (next>=Door && (bits!=complete || place!=generator)) return false;
        *this={Step(next),bits,place};
        return true;
    }
};
