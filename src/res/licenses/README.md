# License texts for bwallc-THIRD-PARTY-NOTICES.txt

`scripts\build_package.py` writes `bwallc-THIRD-PARTY-NOTICES.txt` into the portable zip and the installer: every work of
others in `bwallc.exe` (`WORKS` in the script) with copyright, license, source and its license files, then every
section of `THIRD-PARTY-NOTICES.md` in the repository root except the first (translators, blocklists, installer), then each text
once. The script stops when a license file is missing.

| Folder | Content | Source |
|---|---|---|
| `natsort` | `LICENSE.txt`: Martin Pool's original strnatcmp copyright and zlib license; modified Windows/UTF-16 adaptation in src/lib/rstr.c | [strnatcmp.c at cdd8df9602e727482ae5e051cff74b7ec7ffa07a](https://raw.githubusercontent.com/sourcefrog/natsort/cdd8df9602e727482ae5e051cff74b7ec7ffa07a/strnatcmp.c) |
| `fatcow` | `LICENSE.txt`: name, copyright and license of the FatCow icons as `readme-fatcow.txt` of the set states them, with the URL of the legal code, which icons bwall classic uses unchanged and which it modified | `readme-fatcow.txt` in `fatcow-hosting-icons-3.9.2.zip` (Farm-Fresh v3.92 of April 2014, from http://www.fatcow.com/free-icons); the icon list compared byte for byte against all folders of the set (`..\bwall\docs\icons\fatcow-3.9.2`) |
| `iana` | `LICENSE.txt`: the registry of the port names and its CC0 dedication, with the URL of the legal code | https://www.iana.org/help/licensing-terms |

simplewall and its routine library use `LICENSE` in the repository root (GPL-3.0).
