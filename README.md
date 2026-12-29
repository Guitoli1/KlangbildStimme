# Klangbild Stimme

Gesangskanal mit De-Esser, Echo und Hall, der sich auf Wunsch selbst nach einem Vorbild einstellt. Im blaugrauen Klangbild-Rack-Look – AU, VST3 und Standalone für macOS (Logic Pro).

## Signalweg

```
TRITTSCHALLFILTER → DE-ESSER → KOMPRESSOR → KLANG (Wärme · Präsenz · Luft) → RÖHRENWÄRME → ECHO → HALL → AUSGANG
```

| Abschnitt | Aufgabe |
|---|---|
| **Trittschall** | Hochpass 40–300 Hz gegen Rumpeln, Ständergeräusche und Atemstöße |
| **De-Esser** | Senkt nur das Zischband oberhalb der Frequenz (3–10 kHz) ab – und nur, wenn es im Verhältnis zur Stimme zu laut ist. Dadurch arbeitet er bei leisen und lauten Passagen gleich. Die LED-Kette zeigt die Absenkung. |
| **De-Esser abhören** | Nur das, was abgesenkt wird – so findest du die richtige Frequenz |
| **Kompressor** | Weicher 3:1-Kompressor nach dem De-Esser (Zischlaute lösen ihn nicht aus); VU zeigt die Pegelreduktion |
| **Wärme** | Glocke bei 250 Hz – Körper oder weniger Mulm |
| **Präsenz** | Glocke bei 4,5 kHz – Verständlichkeit, nach vorne |
| **Luft** | Höhen-Shelf bei 12 kHz – Glanz |
| **Röhrenwärme** | Sanfte, leicht unsymmetrische Sättigung |
| **Echo und Hall** | Bandecho (60–700 ms) und Plattenhall (0,4–6 s), dieselben wie in Klangbild Echo und Platte. Bei 0 % sind sie aus; Presets und alte Projekte klingen wie bisher. Auf einer Monospur nimm *Mono → Stereo*, dann steht der Hall breit |

## Nach einem Vorbild einstellen

![Vorbild](docs/vorbild.png)

1. **VORBILD LADEN** oder eine Aufnahme hereinziehen, deren Gesang dir gefällt. Am besten nur die Stimme: Aus einem fertigen Song holt sie in Logic der *Stem Splitter*. In der Wellenform wählst du die Stelle (20 Sekunden).
2. **JETZT SINGEN** und zwei, drei Zeilen singen, oder deine Gesangsspur in Logic abspielen. Es muss nicht dasselbe Lied sein. Drei Sekunden Pause beenden die Aufnahme.
3. Das Plugin probiert im Hintergrund Einstellungen an deiner Aufnahme aus und stellt danach **Trittschall, De-Esser, Kompressor, Klang, Echo, Hall und Ausgang** ein.

**VORHER** wechselt zurück zu deiner alten Einstellung, von Hand geänderte Regler bleiben dabei auf beiden Seiten erhalten. Unter **ZU HÖREN** läuft das **VORBILD** in Schleife, so laut wie deine Stimme, oder **MEINE** Aufnahme durch den Kanalzug: So kannst du in Ruhe an den Reglern drehen.

Zwei Stimmen sind nie gleich. Deshalb geht das Plugin beim Klang bewusst nicht den ganzen Weg, und Mikrofon, Raum und Stimme bleiben deine eigenen. Am genauesten trifft es Hall und Echo.

## Presets

| Preset | Gedacht für |
|---|---|
| Standard | Neutraler Startpunkt |
| Soul-Gesang – warm | Warm, dicht, mit Glanz |
| Blues – rau mit Biss | Mehr Präsenz und Kompression |
| Ballade – nah & offen | Nah, offen, viel Luft |
| Rock – nach vorne | Stark komprimiert, präsent |
| Background-Chor | Schlanker, sitzt hinter der Leadstimme |
| Scharfe Stimme zähmen | Kräftiger De-Esser, weniger Präsenz |
| Sprache / Ansage | Gleichmäßig und verständlich |
| Mundharmonika | Für Blues-Harp: warm, ohne De-Esser, Höhen gedämpft |

Alle Presets sind auf etwa gleiche Lautstärke eingepegelt.

## Installation

Über den [Klangbild Installer](https://github.com/Guitoli1/KlangbildInstaller):

```
curl -fsSL https://raw.githubusercontent.com/Guitoli1/KlangbildInstaller/main/install.sh | bash
```

## Build

JUCE 8 / CMake. GitHub Actions baut auf macOS 15 ein Universal Binary (arm64 + x86_64), signiert ad-hoc und prüft mit `auval`.
