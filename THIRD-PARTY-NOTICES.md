# Third-party notices

bwall classic is licensed under GPL-3.0 (`LICENSE`). This file lists the work of others that the program contains or uses. The packages carry it together with the full license texts as `bwallc-THIRD-PARTY-NOTICES.txt`.

## Works in bwallc.exe

| Work | Use | Copyright | License | Source |
| --- | --- | --- | --- | --- |
| simplewall and its routine library | base of the program (3.9.1) and `src/lib` | © 2016-2026 Henry++, parts © 2012-2026 dmex | GPL-3.0 (`LICENSE`) | https://github.com/henrypp/simplewall |
| strnatcmp | natural sort order, modified (`src/lib/rstr.c`) | © 2000, 2004 Martin Pool | zlib (`src/res/licenses/natsort/LICENSE.txt`) | https://sourcefrog.net/projects/natsort/ |
| FatCow Farm-Fresh Web Icons 3.9.2 | most icons of the toolbar, menus and dialogs; gray variants from the gray version of the set, a few icons modified | © 2009-2014 FatCow Web Hosting | CC BY 3.0 US (`src/res/licenses/fatcow/LICENSE.txt`, with the list of modified icons) | http://www.fatcow.com/free-icons |
| IANA Service Name and Transport Protocol Port Number Registry | port names, with own names and additions | Internet Assigned Numbers Authority | CC0-1.0 (`src/res/licenses/iana/LICENSE.txt`) | https://www.iana.org/assignments/service-names-port-numbers/ |

The application icons, the update icon, the network access icons and the protection icons were made for bwall classic. The search field icons were redrawn after those of simplewall (GPL-3.0).

## Translations

The language files (`bwallc.lng`) build on the translations of simplewall. Texts missing there were added by machine translation. The authors, as named in the files of `bin/i18n`:

- Arabic: Bob (Oman)
- Armenian: hrach mk (texts translated anew since)
- Bulgarian: Руси Димитров (https://github.com/rddim)
- Catalan: https://github.com/eric-l10n
- Chinese (Simplified): imba-tjd, nkh0472, Xingnengmao66
- Chinese (Traditional): Dogkiller87
- Czech: Daniel Gregor
- Dutch: ltGuillaume (GitHub)
- Finnish: Toni Ahola
- French: Largo, Powsey, huldf
- German: Phoenix1747, Henry2o1o, SINE, uDEV2019
- Hungarian: Zityi's Translator Team
- Italian: Stefano Amico, bovirus
- Japanese: Rukoto, 四天王寺
- Korean: WhiteCrowF2
- Persian: Hessam
- Polish: andrewczm (from the commit history of simplewall; the file names no author)
- Portuguese: Luis Neves, Guilherme Seabra
- Portuguese (Brazil): ALFA&ÔMEGA
- Russian: Henry++
- Serbian (Cyrillic and Latin): Adeii Schkartowsky (https://github.com/adeii), Radoš Milićev (https://github.com/rammba)
- Slovak: vaso
- Slovenian: Andrew Poženel (https://github.com/anderlli0053)
- Spanish: Tarkiin, Puche, FredMan95, colorfulparade
- Swedish: 1FF
- Turkish: Alcazer Barış TÜRKGÜCÜ
- Ukrainian: Henaro aka Ironwool
- Vietnamese: BinhNT, TienNV, KMA

## Blocklists

bwall classic contains no blocklist entries. It downloads a list from its publisher only after you turn it on. The terms of the publisher apply to the downloaded list:

- FireHOL Level 1: https://iplists.firehol.org/files/firehol_level1.netset, compiled by FireHOL from the DShield, Feodo, fullbogons and Spamhaus DROP lists. FireHOL states no license of its own for the list and refers to the terms of these sources: https://github.com/firehol/blocklist-ipsets
- Spamhaus DROP and DROPv6: https://www.spamhaus.org/drop/drop.txt and https://www.spamhaus.org/drop/dropv6.txt, © The Spamhaus Project SLU. Free of charge under the DROP Fair Use Policy, which grants no license to the content and excludes the use of the Spamhaus name in marketing: https://www.spamhaus.org/blocklists/drop-fair-use-policy/
- Emerging Threats: https://rules.emergingthreats.net/fwrules/emerging-Block-IPs.txt, © 2003-2026 Emerging Threats, 3-clause BSD license in the header of the list. It includes data from Spamhaus, DShield and abuse.ch.
- WindowsSpyBlocker: https://raw.githubusercontent.com/crazy-max/WindowsSpyBlocker/master/data/firewall/spy.txt, © 2016-2022 CrazyMax, MIT license: https://github.com/crazy-max/WindowsSpyBlocker/blob/master/LICENSE

## Installer

The installer is built with Inno Setup, © 1997-2026 Jordan Russell, portions © 2000-2026 Martijn Laan (https://jrsoftware.org/), under the Inno Setup license: https://jrsoftware.org/files/is/license.txt
