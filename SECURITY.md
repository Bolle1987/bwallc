# Security

[Deutsche Version ↓](#sicherheit)

bwall classic only receives fixes for important bugs. The maintained edition is [bwall](https://github.com/Bolle1987/bwall).

## Reporting a vulnerability

Please report security issues in bwall classic privately through the [bwall repository](https://github.com/Bolle1987/bwall/security/advisories/new). Do not use public issues for security problems.

Mention that the report is about bwall classic, along with its version, whether it is installed or portable, the version of Windows, and the steps that lead to the problem. If bwall has the same problem, it is fixed there. Please do not report problems in bwall classic to the simplewall project.

Logs and crash dumps are in `%ProgramData%\bwallc`, or in the data folder of a portable copy. They can contain file paths and IP addresses, so look through them before you attach them.

## Verifying releases

The installer, portable ZIP and checksum file each have an OpenPGP signature (`.sig`). You need GnuPG to verify the signature.

On the [signing key page](signing-key.asc), choose "Download raw file". Save `signing-key.asc`, the file you want to check and its matching `.sig` file in the same folder. Open PowerShell in that folder and display the key's fingerprint.

```
gpg --show-keys --fingerprint signing-key.asc
```

Compare the full fingerprint with the one on the [signature page](https://boll.digital/signatures/) and the one below.

`32FF C32C 8C06 FD08 4DF2  79EE 5298 917E FAF8 3A05`

Import the key only if all three match. Replace `<version>` with the version number in the file name and run the verification command for the file you downloaded.

```
gpg --import signing-key.asc
gpg --verify bwallc-<version>-setup.exe.sig bwallc-<version>-setup.exe
gpg --verify bwallc-<version>-portable.zip.sig bwallc-<version>-portable.zip
gpg --verify bwallc-<version>.sha256.sig bwallc-<version>.sha256
```

Use the file only if `gpg` confirms a valid signature from the key with this fingerprint. GnuPG may still warn that the key owner's identity is unverified. If you use the checksum file, verify its signature before comparing the hashes.

The signed file `bwallc-<version>.sha256` lists the SHA-256 checksums for both packages.

To compare the installer checksum, run the following command in PowerShell.

```
Get-FileHash bwallc-<version>-setup.exe -Algorithm SHA256
```

## Update checks

Before offering an update, bwall classic checks the program name and the OpenPGP signature of the version file from GitHub. If a different key verifies the file, a manual check shows its fingerprint. Automatic checks warn you only about newer versions. In either case, bwall classic offers no download when the key differs.

<table><tr></tr><tr><td width="10000"></td></tr></table>

# Sicherheit

bwall classic erhält nur noch Korrekturen für wichtige Fehler. Weiterentwickelt wird [bwall](https://github.com/Bolle1987/bwall).

Melden Sie Sicherheitslücken in bwall classic vertraulich über das [Meldeformular von bwall](https://github.com/Bolle1987/bwall/security/advisories/new). Verwenden Sie dafür keine öffentlichen Issues. Bitte melden Sie Probleme mit bwall classic nicht beim simplewall-Projekt.

Nennen Sie die Versionen von bwall classic und Windows. Geben Sie an, ob Sie bwall classic installiert haben oder portabel nutzen. Beschreiben Sie, wie sich das Problem auslösen lässt. Betrifft es auch bwall, wird es dort behoben.

Protokolle und Speicherabbilder finden Sie unter `%ProgramData%\bwallc` oder im Datenordner der portablen Fassung. Sie können Dateipfade und IP-Adressen enthalten. Prüfen Sie die Dateien, bevor Sie sie anhängen.

## Downloads prüfen

Für die Prüfung der OpenPGP-Signatur benötigen Sie GnuPG. Laden Sie den [Signierschlüssel](signing-key.asc) über "Download raw file" herunter. Speichern Sie `signing-key.asc`, die zu prüfende Datei und die passende `.sig`-Datei im selben Ordner. Öffnen Sie dort PowerShell. Die Befehle und den erwarteten Fingerabdruck finden Sie oben unter [Verifying releases](#verifying-releases).

Zeigen Sie mit dem ersten Befehl den vollständigen Fingerabdruck an. Vergleichen Sie ihn mit der Angabe oben und der [Signaturseite](https://boll.digital/signatures/). Importieren Sie den Schlüssel nur, wenn alle drei Werte übereinstimmen.

Ersetzen Sie `<version>` durch die Versionsnummer aus dem Dateinamen und führen Sie den passenden Prüfbefehl für Ihre Datei aus. Verwenden Sie die Datei nur, wenn `gpg` eine gültige Signatur dieses Schlüssels bestätigt. Auch bei gültiger Signatur kann GnuPG melden, dass die Identität des Schlüsselinhabers unbestätigt ist. Wenn Sie die Prüfsummendatei verwenden, prüfen Sie zuerst deren Signatur.

Die signierte Datei `bwallc-<version>.sha256` enthält die SHA-256-Prüfsummen beider Pakete. Der letzte PowerShell-Befehl oben zeigt die Prüfsumme der Installationsdatei an.

## Update-Suche

Bevor bwall classic ein Update anbietet, prüft es den Programmnamen und die OpenPGP-Signatur der Versionsdatei von GitHub. Bestätigt ein anderer Schlüssel die Signatur, zeigt die manuelle Suche dessen Fingerabdruck an. Die automatische Suche warnt nur bei neueren Versionen. Bei einem abweichenden Schlüssel bietet bwall classic in beiden Fällen keinen Download an.
