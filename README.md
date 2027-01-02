# Boekletter

Zet scans van oude boeken (gotische druk, fraktur, oude letter met lange s) om naar gewone tekst.
Je krijgt elke tekst drie keer: letterlijk zoals in het boek, in de spelling van nu, en als leesbare doorlopende tekst.
Veel boeken achter elkaar kan ook.
Voor Windows 7 en nieuwer, ook 32-bit. Alles gebeurt op de eigen pc.

## Installeren

Download [Boekletter-Setup.exe](https://github.com/FranckB2000/Boekletter/releases/latest/download/Boekletter-Setup.exe) en dubbelklik erop.
Verder is er niets nodig. Toont Windows een blauw scherm, klik dan op **Meer informatie** en **Toch uitvoeren**.

## Handleiding

[Handleiding.pdf](https://github.com/FranckB2000/Boekletter/raw/main/Handleiding.pdf): één A4 met grote letters, om af te drukken.

## Een nieuwe versie uitbrengen

1. Pas de code aan.
2. Verhoog het nummer in het bestand `VERSIE`, bijvoorbeeld van `1.3.0` naar `1.3.1`.
3. Push naar `main`.

GitHub bouwt dan de installer en zet hem bij Releases. Gebruikers krijgen bij het starten de vraag om bij te werken.
Zonder nieuw nummer in `VERSIE` wordt er wel gebouwd, maar niets uitgebracht.

## Zelf bouwen

Op Ubuntu 24.04 (ook in WSL):

    sudo apt install g++-mingw-w64-i686-posix nsis cmake ninja-build git unzip python3-pip
    ./bouw.sh

## Indeling

| Map | Inhoud |
| --- | --- |
| `src/main.cpp` | venster, scans lezen, kolommen, tekst wegschrijven |
| `src/leesbaar.h` | leesbare tekst: oude uitdrukkingen, naamvallen en ontkenning, met vaste regels |
| `src/voorbeeld.h` | voorbeeldvenster: scan en tekst naast elkaar |
| `src/spelling.h` | oude spelling naar hedendaagse spelling, met regels en woordenlijst |
| `src/update.h` | nieuwe versie zoeken en ophalen |
| `data/` | leesmodellen, woordenlijst, handleiding en licenties |
| `installer/` | de installer (NSIS) |

De gebruikte software en woordenlijsten van anderen staan in [data/licenties.txt](data/licenties.txt).
