<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/Bolle1987/bwallc" alt="License" /></a>
  <a href="https://github.com/Bolle1987/bwallc/releases/latest"><img src="https://img.shields.io/github/v/release/Bolle1987/bwallc" alt="Latest release" /></a>
  <a href="https://github.com/Bolle1987/bwallc/releases"><img src="https://img.shields.io/github/downloads/Bolle1987/bwallc/total" alt="Downloads" /></a>
</p>

<p align="center"><img src="docs/images/banner.svg" alt="bwall classic" /></p>

[Deutsche Version ↓](#deutsch)

bwall classic is the C edition of bwall, a firewall for Windows that blocks every connection you have not allowed.

> [!IMPORTANT]
> Development of bwall classic has ended.<br>
> The source code remains public so the developers of [simplewall](https://github.com/henrypp/simplewall) can bring any useful changes back to their C version.
>
> For the actively maintained edition, see [bwall](https://github.com/Bolle1987/bwall).

<p align="center"><img src="docs/images/screenshot-en.png" alt="Main window of bwall classic with the list of programs" /></p>

<p align="center"><img src="docs/images/screenshot-rules-en.png" alt="List of custom rules in bwall classic with path rules and address rules" /></p>

<p align="center">
<img src="docs/images/screenshot-path-rule-en.png" width="270" align="top" alt="Editor for a path rule with path pattern, signature check, and action" />
<img src="docs/images/screenshot-alert-en.png" width="270" align="top" alt="Network alert for a blocked program" />
<img src="docs/images/screenshot-options-en.png" width="270" align="top" alt="Options of bwall classic" />
</p>

## Download

Get the latest version from [Releases](https://github.com/Bolle1987/bwallc/releases/latest). bwall classic runs on Windows 10 and 11 (x64) and needs administrator rights. Windows 10 is supported but tested only occasionally.

| Package | Use |
| --- | --- |
| `bwallc-<version>-setup.exe` | Installer for all users, keeps settings and rules in `%ProgramData%\bwallc` |
| `bwallc-<version>-portable.zip` | Unpack and run, keeps settings and rules next to `bwallc.exe`. The ZIP contains an empty `portable.dat`. When updating, do not replace an existing one, because it may hold chosen storage locations. |

> [!NOTE]
> Keep the portable copy in a folder that only administrators can write to. Otherwise other programs could replace `bwallc.exe` or change its rules.

## Features

- Allow or block programs, Store apps, and Windows services with a checkbox, permanently or for a limited time
- Decide on new connections in a network alert, which also names the Windows service behind `svchost.exe`
- Create address rules by protocol, direction, address, port, and app
- Create path rules with `*` for changing version folders, optionally with a check of the signature or file hash
- Load blocklists from preset sources or from your own addresses and files, and update them on a schedule
- Keep basic Windows functions such as DNS and DHCP working with built-in system rules
- Limit network access to trusted apps, or lock inbound, outbound, or all traffic at once
- See current connections and the connection history, and write a log file if needed
- Try changes that could cut off a Remote Desktop session for 10 seconds before they become permanent
- Choose a light or dark theme, and open the manual for the current window with F1

An allowed app may connect out and accept inbound connections. Separate settings for each direction are available only in bwall.

The filters are part of the Windows Filtering Platform and stay active when bwall classic is not running.

Turn on the filters of only one of these programs at a time: bwall classic, bwall, or the program both are based on. Each one sets its own filters, and they interfere with each other.

## Quick start

1. Run the installer and start bwall classic.
2. Click "Protection inactive" on the left of the toolbar and choose whether protection stays on permanently or until the next restart.
3. Answer network alerts with "Allow" or "Block".
4. Change a decision later with the checkbox on the "Programs", "Store", or "Services" tab.

The packages contain the manual for bwall classic as a file. The [online manual](https://boll.digital/bwall/manual/) describes bwall and differs in a few places.

## Privacy

bwall classic sends no usage data. It goes online only for these functions:

- Update check: asks GitHub for the latest version when you choose "Check for updates", or once a day if you agree at the first start
- Blocklists: downloaded from the sources you use
- Host names: looked up through DNS for the addresses shown in lists and alerts, on by default, can be turned off
- Certificate revocation checks: ask the certificate authority of a signed program, off by default

Digital signatures of programs are also checked by default. Without the revocation check, this needs no internet access.

## Languages

The interface is available in 30 languages: Arabic, Armenian, Bulgarian, Catalan, Chinese (Simplified and Traditional), Czech, Dutch, English, Finnish, French, German, Hungarian, Italian, Japanese, Korean, Persian, Polish, Portuguese, Portuguese (Brazil), Russian, Serbian (Cyrillic and Latin), Slovak, Slovenian, Spanish, Swedish, Turkish, Ukrainian, and Vietnamese. They are the same languages as in bwall. The translations were completed by machine and have not been reviewed by native speakers. The manual is available in English and German.

## Build

Requires Visual Studio 2026 or its Build Tools with the C++ desktop workload (MSVC v145) and a Windows SDK. Run this in the "x64 Native Tools Command Prompt":

```
msbuild bwall.sln -property:Configuration=Release -property:Platform=x64
```

The program is then at `build\release\bwallc.exe`.

## Questions and bug reports

Ask questions about bwall classic in [bwall Discussions](https://github.com/Bolle1987/bwall/discussions). Report bugs in [bwall Issues](https://github.com/Bolle1987/bwall/issues).

## Security

Please report security issues privately as described in [SECURITY.md](SECURITY.md).

## License

GPL-3.0-only, see [LICENSE](LICENSE).

bwall classic is a modified version of [simplewall](https://github.com/henrypp/simplewall) 3.9.1, Copyright (c) 2016-2026 Henry++, and contains his routine library (`src/lib`). The changes are Copyright (c) 2027 Bolle and are listed in [CHANGELOG.md](CHANGELOG.md).

Most icons come from the FatCow Farm-Fresh Web Icons ([CC BY 3.0 US](src/res/licenses/fatcow/LICENSE.txt)), some of them modified. The port names come from the IANA registry (CC0). [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) lists all works of others, the translators, and the terms of the blocklists.

## Support

If bwall classic is useful to you, you can [say thanks](https://chris-boll.de/donate).

<table><tr></tr><tr><td width="10000"></td></tr></table>

<a name="deutsch"></a>

<p align="center"><img src="docs/images/banner.svg" alt="bwall classic" /></p>

bwall classic ist die C-Ausgabe von bwall, einer Firewall für Windows, die jede nicht erlaubte Verbindung sperrt.

> [!IMPORTANT]
> bwall classic wird nicht mehr weiterentwickelt.<br>
> Der Quellcode bleibt öffentlich, damit die Entwickler von [simplewall](https://github.com/henrypp/simplewall) bei Bedarf Verbesserungen in ihre C-Version übernehmen können.
>
> Weiterentwickelt wird [bwall](https://github.com/Bolle1987/bwall).

<p align="center"><img src="docs/images/screenshot-de.png" alt="Hauptfenster von bwall classic mit der Programmliste" /></p>

<p align="center"><img src="docs/images/screenshot-rules-de.png" alt="Liste der eigenen Regeln in bwall classic mit Pfadregeln und Adressregeln" /></p>

<p align="center">
<img src="docs/images/screenshot-path-rule-de.png" width="270" align="top" alt="Editor für eine Pfadregel mit Pfadmuster, Signaturprüfung und Aktion" />
<img src="docs/images/screenshot-alert-de.png" width="270" align="top" alt="Netzwerkalarm für ein blockiertes Programm" />
<img src="docs/images/screenshot-options-de.png" width="270" align="top" alt="Optionen von bwall classic" />
</p>

## Download

Die neueste Version gibt es unter [Releases](https://github.com/Bolle1987/bwallc/releases/latest). bwall classic läuft unter Windows 10 und 11 (x64) und braucht Administratorrechte. Windows 10 wird unterstützt, aber nur gelegentlich getestet.

| Paket | Verwendung |
| --- | --- |
| `bwallc-<version>-setup.exe` | Installer für alle Benutzer, speichert Einstellungen und Regeln in `%ProgramData%\bwallc` |
| `bwallc-<version>-portable.zip` | Entpacken und starten, speichert Einstellungen und Regeln neben `bwallc.exe`. Das ZIP enthält eine leere `portable.dat`. Eine vorhandene beim Aktualisieren nicht ersetzen, weil darin gewählte Speicherorte stehen können. |

> [!NOTE]
> Legen Sie die portable Fassung in einen Ordner, in den nur Administratoren schreiben dürfen. Andere Programme könnten sonst `bwallc.exe` ersetzen oder die Regeln ändern.

## Funktionen

- Programme, Store-Apps und Windows-Dienste per Häkchen erlauben oder sperren, dauerhaft oder auf Zeit
- Über neue Verbindungen in einem Netzwerkalarm entscheiden, der auch den Windows-Dienst hinter `svchost.exe` nennt
- Adressregeln nach Protokoll, Richtung, Adresse, Port und App anlegen
- Pfadregeln mit `*` für wechselnde Versionsordner anlegen, auf Wunsch mit Prüfung von Signatur oder Datei-Hash
- Blocklisten aus vorgegebenen Quellen oder von eigenen Adressen und Dateien laden und nach Zeitplan aktualisieren
- Grundfunktionen von Windows wie DNS und DHCP mit eingebauten Systemregeln am Laufen halten
- Den Netzzugriff auf vertraute Apps beschränken oder eingehenden, ausgehenden oder allen Verkehr sofort sperren
- Aktuelle Verbindungen und den Verbindungsverlauf ansehen und bei Bedarf eine Protokolldatei schreiben
- Änderungen, die eine Remotedesktop-Sitzung trennen könnten, 10 Sekunden lang ausprobieren, bevor sie dauerhaft gelten
- Helles oder dunkles Design wählen und mit F1 das Handbuch zum aktuellen Fenster öffnen

Eine erlaubte App darf Verbindungen nach außen aufbauen und eingehende annehmen. Getrennte Einstellungen je Richtung gibt es nur in bwall.

Die Filter gehören zur Windows-Filterplattform und bleiben aktiv, auch wenn bwall classic nicht läuft.

Schalten Sie die Filter immer nur in einem dieser Programme ein: bwall classic, bwall oder das Programm, auf dem beide beruhen. Jedes setzt eigene Filter, und diese beeinflussen sich gegenseitig.

## Schnellstart

1. Installer ausführen und bwall classic starten.
2. Links in der Symbolleiste auf "Schutz inaktiv" klicken und wählen, ob der Schutz dauerhaft oder bis zum Neustart gilt.
3. Netzwerkalarme mit "Erlauben" oder "Blockieren" beantworten.
4. Eine Entscheidung später über das Häkchen im Tab "Programme", "Store" oder "Dienste" ändern.

Den Paketen liegt das Handbuch zu bwall classic als Datei bei. Das [Online-Handbuch](https://boll.digital/bwall/manual/) beschreibt bwall und weicht an einigen Stellen ab.

## Datenschutz

bwall classic überträgt keine Nutzungsdaten. Es geht nur für diese Funktionen ins Internet:

- Suche nach Updates: fragt bei GitHub nach der neuesten Version, wenn Sie "Nach Updates suchen" wählen, oder einmal am Tag, wenn Sie dem beim ersten Start zustimmen
- Blocklisten: Download aus den Quellen, die Sie verwenden
- Hostnamen: DNS-Abfrage für die Adressen in Listen und Netzwerkalarmen, ab Werk an, abschaltbar
- Sperrprüfung von Zertifikaten: Anfrage bei der Zertifizierungsstelle eines signierten Programms, ab Werk aus

Auch die Prüfung digitaler Signaturen von Programmen ist ab Werk an. Ohne die Sperrprüfung braucht sie kein Internet.

## Sprachen

Die Oberfläche gibt es in 30 Sprachen: Arabisch, Armenisch, Bulgarisch, Chinesisch (vereinfacht und traditionell), Deutsch, Englisch, Finnisch, Französisch, Italienisch, Japanisch, Katalanisch, Koreanisch, Niederländisch, Persisch, Polnisch, Portugiesisch, Portugiesisch (Brasilien), Russisch, Schwedisch, Serbisch (kyrillisch und lateinisch), Slowakisch, Slowenisch, Spanisch, Tschechisch, Türkisch, Ukrainisch, Ungarisch und Vietnamesisch. Es sind dieselben Sprachen wie in bwall. Die Übersetzungen wurden maschinell vervollständigt und nicht von Muttersprachlern geprüft. Das Handbuch gibt es auf Deutsch und Englisch.

## Bauen

Voraussetzung: Visual Studio 2026 oder dessen Build Tools mit der Workload für C++-Desktopentwicklung (MSVC v145) und ein Windows SDK. In der "x64 Native Tools Command Prompt" ausführen:

```
msbuild bwall.sln -property:Configuration=Release -property:Platform=x64
```

Das Programm liegt danach unter `build\release\bwallc.exe`.

## Fragen und Fehler

Stellen Sie Fragen zu bwall classic in den [Discussions von bwall](https://github.com/Bolle1987/bwall/discussions). Melden Sie Fehler in den [Issues von bwall](https://github.com/Bolle1987/bwall/issues).

## Sicherheit

Sicherheitslücken bitte vertraulich melden, wie in [SECURITY.md](SECURITY.md#sicherheit) beschrieben.

## Lizenz

GPL-3.0-only, siehe [LICENSE](LICENSE).

bwall classic ist eine geänderte Fassung von [simplewall](https://github.com/henrypp/simplewall) 3.9.1, Copyright (c) 2016-2026 Henry++, und enthält dessen Bibliothek routine (`src/lib`). Die Änderungen sind Copyright (c) 2027 Bolle und stehen in [CHANGELOG.md](CHANGELOG.md).

Die meisten Symbole stammen aus den FatCow Farm-Fresh Web Icons ([CC BY 3.0 US](src/res/licenses/fatcow/LICENSE.txt)), einige davon geändert. Die Portnamen stammen aus dem Verzeichnis der IANA (CC0). [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) nennt alle fremden Bestandteile, die Übersetzer und die Bedingungen der Blocklisten.

## Danke sagen

Wenn Ihnen bwall classic hilft, können Sie [Danke sagen](https://chris-boll.de/danke).
