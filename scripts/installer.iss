; Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#if Ver < EncodeVer(7, 1, 1, 0)
  #error Inno Setup 7.1.1 or later is required
#endif
#ifndef AppName
  #define AppName "bwall classic"
#endif
#ifndef AppNameShort
  #define AppNameShort "bwallc"
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef AppVersionNumeric
  #define AppVersionNumeric "0.0.0"
#endif
#ifndef FilesDir
  #error FilesDir is not defined: build the installer with scripts\build_package.py
#endif
#ifndef AppIcon
  #define AppIcon "..\src\res\img\bwall.ico"
#endif

#define AppExe AppNameShort + ".exe"
; the own lines in portable.dat: this + "-fixed" or "-moving", written in lower case
#define MarkerName LowerCase(AppNameShort)
#define AppUrl "https://github.com/Bolle1987/bwallc"

[Setup]
; fixed for all versions: Inno finds the previous installation and its folder by this id
AppId={{A2975829-D509-4949-84BF-098E9C1ABD0E}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Bolle
AppPublisherURL={#AppUrl}
AppSupportURL=https://github.com/Bolle1987/bwall/issues
AppUpdatesURL={#AppUrl}/releases
AppCopyright=(c) 2027 Bolle. Based on simplewall (c) 2016-2026 Henry++.
VersionInfoVersion={#AppVersionNumeric}
VersionInfoTextVersion={#AppVersion}
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersionNumeric}
VersionInfoProductTextVersion={#AppVersion}
VersionInfoCompany=Bolle
VersionInfoDescription={#AppName} installer
DefaultDirName={autopf}\{#AppNameShort}
DisableWelcomePage=no
DisableDirPage=auto
DisableProgramGroupPage=yes
PrivilegesRequired=admin
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern dynamic
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage
UsePreviousLanguage=no
UsePreviousTasks=no
; the program is closed by CloseRunningApp; setup aborts if it stays open
CloseApplications=no
RestartApplications=no
SetupIconFile={#AppIcon}
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
; a portable copy gets neither an uninstaller nor an entry in Apps & Features; evaluated after
; the wizard, so the task selection is known (IsPortableInstall). Those of an installed copy in
; the same folder are removed by RemoveInstalledUninstaller.
Uninstallable=not IsPortableInstall
CreateUninstallRegKey=not IsPortableInstall
#if FileExists(FilesDir + "\" + AppNameShort + "-License.txt")
LicenseFile={#FilesDir}\{#AppNameShort}-License.txt
#endif
#ifdef WizardImage
WizardImageFile={#WizardImage}
WizardImageFileDynamicDark={#WizardImage}
WizardImageStretch=no
#endif
#ifdef WizardSmallImage
WizardSmallImageFile={#WizardSmallImage}
WizardSmallImageFileDynamicDark={#WizardSmallImage}
#endif
; build_package.py sets the output folder (/O) and the file name (/F)
OutputDir=..\dist
OutputBaseFilename={#AppNameShort}-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ar"; MessagesFile: "compiler:Languages\Arabic.isl"
Name: "hy"; MessagesFile: "compiler:Languages\Armenian.isl"
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "bg"; MessagesFile: "compiler:Languages\Bulgarian.isl"
Name: "ca"; MessagesFile: "compiler:Languages\Catalan.isl"
Name: "co"; MessagesFile: "compiler:Languages\Corsican.isl"
Name: "cs"; MessagesFile: "compiler:Languages\Czech.isl"
Name: "da"; MessagesFile: "compiler:Languages\Danish.isl"
Name: "nl"; MessagesFile: "compiler:Languages\Dutch.isl"
Name: "fi"; MessagesFile: "compiler:Languages\Finnish.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "he"; MessagesFile: "compiler:Languages\Hebrew.isl"
Name: "hu"; MessagesFile: "compiler:Languages\Hungarian.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "ko"; MessagesFile: "compiler:Languages\Korean.isl"
Name: "no"; MessagesFile: "compiler:Languages\Norwegian.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "pt"; MessagesFile: "compiler:Languages\Portuguese.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "sk"; MessagesFile: "compiler:Languages\Slovak.isl"
Name: "sl"; MessagesFile: "compiler:Languages\Slovenian.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "sv"; MessagesFile: "compiler:Languages\Swedish.isl"
Name: "ta"; MessagesFile: "compiler:Languages\Tamil.isl"
Name: "th"; MessagesFile: "compiler:Languages\Thai.isl"
Name: "tr"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "uk"; MessagesFile: "compiler:Languages\Ukrainian.isl"

#ifndef InstallerMessages
  #error InstallerMessages is not defined: check the installer with the messages from scripts\build_package.py
#endif
#include InstallerMessages

[CustomMessages]
MarkerFailed=Could not update the storage location in %1. Close other installers and try again.
de.MarkerFailed=Der Speicherort in %1 konnte nicht aktualisiert werden. Schließen Sie andere Installer und versuchen Sie es erneut.
en.MarkerUnchanged=The installation mode has not changed. Check that you can write to portable.dat, then run Setup again.
ar.MarkerUnchanged=لم يتغير وضع التثبيت. تأكد من إمكانية الكتابة إلى ملف portable.dat ثم شغّل برنامج التثبيت من جديد.
hy.MarkerUnchanged=Տեղադրման եղանակը չի փոխվել։ Ստուգեք, որ կարող եք գրել portable.dat ֆայլում, ապա կրկին գործարկեք տեղադրիչը։
ptbr.MarkerUnchanged=O modo de instalação não foi alterado. Verifique se você pode gravar em portable.dat e execute o instalador novamente.
bg.MarkerUnchanged=Режимът на инсталиране не е променен. Проверете дали можете да записвате в portable.dat и стартирайте инсталатора отново.
ca.MarkerUnchanged=El mode d’instal·lació no ha canviat. Comproveu que podeu escriure a portable.dat i torneu a executar l’instal·lador.
co.MarkerUnchanged=U modu d’installazione ùn hè micca cambiatu. Verificate chì vo pudete scrive in portable.dat è rilanciate u prugramma d’installazione.
cs.MarkerUnchanged=Režim instalace se nezměnil. Ověřte, zda můžete zapisovat do souboru portable.dat, a spusťte instalaci znovu.
da.MarkerUnchanged=Installationstypen er ikke ændret. Kontrollér, at du kan skrive til portable.dat, og kør installationsprogrammet igen.
nl.MarkerUnchanged=De installatiemodus is niet gewijzigd. Controleer of u naar portable.dat kunt schrijven en start het installatieprogramma opnieuw.
fi.MarkerUnchanged=Asennustapa ei muuttunut. Tarkista, että voit kirjoittaa tiedostoon portable.dat, ja käynnistä asennusohjelma uudelleen.
fr.MarkerUnchanged=Le mode d’installation n’a pas changé. Vérifiez que vous pouvez écrire dans le fichier portable.dat, puis relancez le programme d’installation.
de.MarkerUnchanged=Die Installationsart wurde nicht geändert. Prüfen Sie den Schreibzugriff auf portable.dat und starten Sie das Setup erneut.
he.MarkerUnchanged=מצב ההתקנה לא השתנה. ודאו שניתן לכתוב לקובץ portable.dat והפעילו שוב את תוכנית ההתקנה.
hu.MarkerUnchanged=A telepítés módja nem változott. Ellenőrizze, hogy írhat-e a portable.dat fájlba, majd futtassa újra a telepítőt.
it.MarkerUnchanged=La modalità di installazione non è cambiata. Verificare di poter scrivere nel file portable.dat e riavviare il programma di installazione.
ja.MarkerUnchanged=インストール方法は変更されていません。 portable.dat に書き込めることを確認し、セットアップを再実行してください。
ko.MarkerUnchanged=설치 방식이 변경되지 않았습니다. portable.dat에 쓸 수 있는지 확인한 후 설치 프로그램을 다시 실행하세요.
no.MarkerUnchanged=Installasjonsmåten er ikke endret. Kontroller at du kan skrive til portable.dat, og kjør installasjonsprogrammet på nytt.
pl.MarkerUnchanged=Tryb instalacji nie został zmieniony. Sprawdź, czy możesz zapisywać dane w pliku portable.dat, i ponownie uruchom instalator.
pt.MarkerUnchanged=O modo de instalação não foi alterado. Verifique se pode escrever em portable.dat e execute novamente o instalador.
ru.MarkerUnchanged=Режим установки не изменён. Проверьте, доступен ли файл portable.dat для записи, и снова запустите программу установки.
sk.MarkerUnchanged=Režim inštalácie sa nezmenil. Overte, či môžete zapisovať do súboru portable.dat, a znova spustite inštaláciu.
sl.MarkerUnchanged=Način namestitve se ni spremenil. Preverite, ali lahko pišete v datoteko portable.dat, in ponovno zaženite namestitveni program.
es.MarkerUnchanged=El modo de instalación no ha cambiado. Compruebe que puede escribir en portable.dat y vuelva a ejecutar el instalador.
sv.MarkerUnchanged=Installationsläget har inte ändrats. Kontrollera att du kan skriva till portable.dat och kör installationsprogrammet igen.
ta.MarkerUnchanged=நிறுவல் முறை மாற்றப்படவில்லை. portable.dat கோப்பில் எழுத முடியுமா எனச் சரிபார்த்து, நிறுவல் நிரலை மீண்டும் இயக்கவும்.
th.MarkerUnchanged=โหมดการติดตั้งไม่ได้เปลี่ยนแปลง ตรวจสอบว่าคุณเขียนข้อมูลลงใน portable.dat ได้ แล้วเรียกใช้โปรแกรมติดตั้งอีกครั้ง
tr.MarkerUnchanged=Kurulum türü değişmedi. portable.dat dosyasına yazabildiğinizi doğrulayıp kurulum programını yeniden çalıştırın.
uk.MarkerUnchanged=Режим установлення не змінено. Перевірте, чи доступний файл portable.dat для запису, і знову запустіть програму встановлення.
; %1 is the program name, in MarkerFailed the marker path
en.StartMenuShortcut=Create a Start menu shortcut
en.OtherTasks=Other:
en.InstallPortable=Install portable (settings in the program folder)
en.DeleteSettings=Also delete settings and rules
en.FiltersDeclined=%1 was not removed because its filters are still active and their removal was declined. Run the uninstaller again and confirm, or disable protection in %1 first.
en.FiltersFailed=The filters of %1 could not be removed, so %1 was not removed. See the error log of %1.
en.UpdateFailed=Could not install update.%n%n%1 cannot be started. Download the installer from the project page and run it again.

de.StartMenuShortcut=Verknüpfung im Startmenü erstellen
de.OtherTasks=Weitere:
de.InstallPortable=Portabel installieren (Einstellungen im Programmordner)
de.DeleteSettings=Einstellungen und Regeln ebenfalls löschen
de.FiltersDeclined=%1 wurde nicht entfernt, weil die Filter noch aktiv sind und ihr Entfernen abgelehnt wurde. Starten Sie die Deinstallation erneut und bestätigen Sie, oder deaktivieren Sie vorher den Schutz in %1.
de.FiltersFailed=Die Filter von %1 konnten nicht entfernt werden. %1 wurde daher nicht entfernt. Details stehen im Fehlerprotokoll von %1.
de.UpdateFailed=Update konnte nicht installiert werden.%n%n%1 lässt sich nicht starten. Bitte das Setup von der Projektseite herunterladen und erneut ausführen.

; machine translated
ar.StartMenuShortcut=إنشاء اختصار في قائمة ابدأ
ar.OtherTasks=أخرى:
ar.InstallPortable=تثبيت محمول (الإعدادات في مجلد البرنامج)
ar.DeleteSettings=حذف الإعدادات والقواعد أيضًا
ar.FiltersDeclined=لا تزال عوامل تصفية %1 نشطة لأنه تم رفض إزالتها، لذلك لم تتم إزالة %1. شغّل برنامج إلغاء التثبيت مرة أخرى وقم بالتأكيد، أو عطّل الحماية في %1 أولاً.
ar.FiltersFailed=تعذّرت إزالة عوامل تصفية %1، لذلك لم تتم إزالة %1. راجع سجل أخطاء %1.
ar.UpdateFailed=تعذر تثبيت التحديث.%n%nلا يمكن تشغيل %1. نزّل برنامج التثبيت من صفحة المشروع وشغّله مرة أخرى.

; machine translated
hy.StartMenuShortcut=Ստեղծել դյուրանցում Start ցանկում
hy.OtherTasks=Այլ:
hy.InstallPortable=Տեղադրել շարժական (կարգավորումները ծրագրի թղթապանակում)
hy.DeleteSettings=Ջնջել նաև կարգավորումները և կանոնները
hy.FiltersDeclined=%1-ի զտիչները դեռ ակտիվ են, քանի որ դրանց հեռացումը մերժվել է, ուստի %1-ը չի հեռացվել։ Կրկին գործարկեք ապատեղադրիչը և հաստատեք, կամ նախ անջատեք պաշտպանությունը %1-ում։
hy.FiltersFailed=%1-ի զտիչները հնարավոր չեղավ հեռացնել, ուստի %1-ը չի հեռացվել։ Տե՛ս %1-ի սխալների մատյանը։
hy.UpdateFailed=Չհաջողվեց տեղադրել թարմացումը։%n%n%1-ը հնարավոր չէ գործարկել։ Ներբեռնեք տեղադրիչը նախագծի էջից և կրկին գործարկեք այն։

; machine translated
ptbr.StartMenuShortcut=Criar um atalho no menu Iniciar
ptbr.OtherTasks=Outras:
ptbr.InstallPortable=Instalar como portátil (configurações na pasta do programa)
ptbr.DeleteSettings=Excluir também as configurações e regras
ptbr.FiltersDeclined=Os filtros do %1 ainda estão ativos porque a remoção foi recusada, então o %1 não foi removido. Execute o desinstalador novamente e confirme, ou desative a proteção no %1 primeiro.
ptbr.FiltersFailed=Não foi possível remover os filtros do %1, então o %1 não foi removido. Consulte o log de erros do %1.
ptbr.UpdateFailed=Não foi possível instalar a atualização.%n%nNão é possível iniciar o %1. Baixe o instalador na página do projeto e execute-o novamente.

; machine translated
bg.StartMenuShortcut=Създаване на пряк път в менюто "Старт"
bg.OtherTasks=Други:
bg.InstallPortable=Преносима инсталация (настройките в папката на програмата)
bg.DeleteSettings=Изтриване и на настройките и правилата
bg.FiltersDeclined=Филтрите на %1 все още са активни, защото премахването им беше отказано, затова %1 не беше премахната. Стартирайте деинсталатора отново и потвърдете или първо изключете защитата в %1.
bg.FiltersFailed=Филтрите на %1 не можаха да бъдат премахнати, затова %1 не беше премахната. Вижте дневника за грешки на %1.
bg.UpdateFailed=Обновяването не можа да бъде инсталирано.%n%n%1 не може да се стартира. Изтеглете инсталатора от страницата на проекта и го стартирайте отново.

; machine translated
ca.StartMenuShortcut=Crea una drecera al menú Inici
ca.OtherTasks=Altres:
ca.InstallPortable=Instal·lació portable (configuració a la carpeta del programa)
ca.DeleteSettings=Suprimeix també la configuració i les regles
ca.FiltersDeclined=Els filtres de %1 encara estan actius perquè se n'ha rebutjat l'eliminació, per tant %1 no s'ha eliminat. Torneu a executar el desinstal·lador i confirmeu-ho, o desactiveu primer la protecció a %1.
ca.FiltersFailed=No s'han pogut eliminar els filtres de %1, per tant %1 no s'ha eliminat. Consulteu el registre d'errors de %1.
ca.UpdateFailed=No s'ha pogut instal·lar l'actualització.%n%nNo es pot iniciar %1. Baixeu l'instal·lador de la pàgina del projecte i torneu-lo a executar.

; machine translated
co.StartMenuShortcut=Creà un accurtatoghju in u menù Principià
co.OtherTasks=Altri:
co.InstallPortable=Installazione purtatile (parametri in u cartulare di u prugramma)
co.DeleteSettings=Squassà dinò i parametri è e regule
co.FiltersDeclined=I filtri di %1 sò sempre attivi perchè a so supressione hè stata ricusata, allora %1 ùn hè micca statu cacciatu. Lanciate torna u disinstallatore è cunfirmate, o disattivate prima a prutezzione in %1.
co.FiltersFailed=I filtri di %1 ùn anu micca pussutu esse cacciati, allora %1 ùn hè micca statu cacciatu. Fighjate u ghjurnale di l'errori di %1.
co.UpdateFailed=Ùn hè micca pussibule d'installà l'aghjurnamentu.%n%n%1 ùn si pò micca lancià. Scaricate l'installatore da a pagina di u prughjettu è lanciatelu torna.

; machine translated
cs.StartMenuShortcut=Vytvořit zástupce v nabídce Start
cs.OtherTasks=Další:
cs.InstallPortable=Instalovat jako přenosnou verzi (nastavení ve složce programu)
cs.DeleteSettings=Odstranit také nastavení a pravidla
cs.FiltersDeclined=Filtry aplikace %1 jsou stále aktivní, protože jejich odebrání bylo odmítnuto, proto aplikace %1 nebyla odebrána. Spusťte odinstalaci znovu a potvrďte ji, nebo nejprve zakažte ochranu v aplikaci %1.
cs.FiltersFailed=Filtry aplikace %1 nebylo možné odebrat, proto aplikace %1 nebyla odebrána. Podívejte se do protokolu chyb aplikace %1.
cs.UpdateFailed=Aktualizaci nelze nainstalovat.%n%nAplikaci %1 nelze spustit. Stáhněte si instalátor ze stránky projektu a spusťte jej znovu.

; machine translated
da.StartMenuShortcut=Opret en genvej i menuen Start
da.OtherTasks=Andet:
da.InstallPortable=Installer som bærbar (indstillinger i programmappen)
da.DeleteSettings=Slet også indstillinger og regler
da.FiltersDeclined=Filtrene i %1 er stadig aktive, fordi fjernelsen blev afvist, så %1 blev ikke fjernet. Kør afinstallationen igen og bekræft, eller deaktiver først beskyttelsen i %1.
da.FiltersFailed=Filtrene i %1 kunne ikke fjernes, så %1 blev ikke fjernet. Se fejlloggen for %1.
da.UpdateFailed=Opdateringen kunne ikke installeres.%n%n%1 kan ikke startes. Hent installationsprogrammet fra projektsiden, og kør det igen.

; machine translated
nl.StartMenuShortcut=Een snelkoppeling in het Startmenu maken
nl.OtherTasks=Overige:
nl.InstallPortable=Draagbaar installeren (instellingen in de programmamap)
nl.DeleteSettings=Ook instellingen en regels verwijderen
nl.FiltersDeclined=De filters van %1 zijn nog actief omdat het verwijderen ervan is geweigerd, daarom is %1 niet verwijderd. Voer het verwijderprogramma opnieuw uit en bevestig, of schakel eerst de bescherming in %1 uit.
nl.FiltersFailed=De filters van %1 konden niet worden verwijderd, daarom is %1 niet verwijderd. Zie het foutenlogboek van %1.
nl.UpdateFailed=Update kon niet worden geïnstalleerd.%n%n%1 kan niet worden gestart. Download het installatieprogramma van de projectpagina en voer het opnieuw uit.

; machine translated
fi.StartMenuShortcut=Luo pikakuvake Käynnistä-valikkoon
fi.OtherTasks=Muut:
fi.InstallPortable=Asenna siirrettävänä (asetukset ohjelmakansioon)
fi.DeleteSettings=Poista myös asetukset ja säännöt
fi.FiltersDeclined=Ohjelman %1 suodattimet ovat yhä käytössä, koska niiden poisto hylättiin, joten ohjelmaa %1 ei poistettu. Suorita asennuksen poisto uudelleen ja vahvista, tai poista suojaus ensin käytöstä ohjelmassa %1.
fi.FiltersFailed=Ohjelman %1 suodattimia ei voitu poistaa, joten ohjelmaa %1 ei poistettu. Katso ohjelman %1 virheloki.
fi.UpdateFailed=Päivitystä ei voitu asentaa.%n%nOhjelmaa %1 ei voi käynnistää. Lataa asennusohjelma projektin sivulta ja suorita se uudelleen.

; machine translated
fr.StartMenuShortcut=Créer un raccourci dans le menu Démarrer
fr.OtherTasks=Autres :
fr.InstallPortable=Installation portable (paramètres dans le dossier du programme)
fr.DeleteSettings=Supprimer également les paramètres et les règles
fr.FiltersDeclined=Les filtres de %1 sont toujours actifs car leur suppression a été refusée ; %1 n'a donc pas été supprimé. Relancez la désinstallation et confirmez, ou désactivez d'abord la protection dans %1.
fr.FiltersFailed=Les filtres de %1 n'ont pas pu être supprimés ; %1 n'a donc pas été supprimé. Consultez le journal des erreurs de %1.
fr.UpdateFailed=Impossible d'installer la mise à jour.%n%nImpossible de démarrer %1. Téléchargez le programme d'installation depuis la page du projet et exécutez-le à nouveau.

; machine translated
he.StartMenuShortcut=צור קיצור דרך בתפריט התחל
he.OtherTasks=אחר:
he.InstallPortable=התקנה ניידת (ההגדרות בתיקיית התוכנה)
he.DeleteSettings=מחק גם את ההגדרות והכללים
he.FiltersDeclined=המסננים של %1 עדיין פעילים כי הסרתם נדחתה, ולכן %1 לא הוסר. הפעל שוב את מסיר ההתקנה ואשר, או השבת תחילה את ההגנה ב-%1.
he.FiltersFailed=לא ניתן היה להסיר את המסננים של %1, ולכן %1 לא הוסר. עיין ביומן השגיאות של %1.
he.UpdateFailed=לא ניתן היה להתקין את העדכון.%n%nלא ניתן להפעיל את %1. הורד את תוכנית ההתקנה מדף הפרויקט והפעל אותה שוב.

; machine translated
hu.StartMenuShortcut=Parancsikon létrehozása a Start menüben
hu.OtherTasks=Egyéb:
hu.InstallPortable=Hordozható telepítés (beállítások a program mappájában)
hu.DeleteSettings=A beállítások és szabályok törlése is
hu.FiltersDeclined=A(z) %1 szűrői még aktívak, mert eltávolításukat elutasították, ezért a(z) %1 nem lett eltávolítva. Futtassa újra az eltávolítót és erősítse meg, vagy előbb tiltsa le a védelmet a(z) %1 programban.
hu.FiltersFailed=A(z) %1 szűrőit nem sikerült eltávolítani, ezért a(z) %1 nem lett eltávolítva. Nézze meg a(z) %1 hibanaplóját.
hu.UpdateFailed=Nem sikerült telepíteni a frissítést.%n%nA(z) %1 nem indítható el. Töltse le a telepítőt a projekt oldaláról, és futtassa újra.

; machine translated
it.StartMenuShortcut=Crea un collegamento nel menu Start
it.OtherTasks=Altro:
it.InstallPortable=Installazione portatile (impostazioni nella cartella del programma)
it.DeleteSettings=Elimina anche impostazioni e regole
it.FiltersDeclined=I filtri di %1 sono ancora attivi perché la loro rimozione è stata rifiutata, quindi %1 non è stato rimosso. Esegui di nuovo la disinstallazione e conferma, oppure disabilita prima la protezione in %1.
it.FiltersFailed=Impossibile rimuovere i filtri di %1, quindi %1 non è stato rimosso. Consulta il registro errori di %1.
it.UpdateFailed=Impossibile installare l'aggiornamento.%n%nImpossibile avviare %1. Scarica il programma di installazione dalla pagina del progetto ed eseguilo di nuovo.

; machine translated
ja.StartMenuShortcut=スタート メニューにショートカットを作成する
ja.OtherTasks=その他:
ja.InstallPortable=ポータブルとしてインストールする (設定をプログラム フォルダーに保存)
ja.DeleteSettings=設定とルールも削除する
ja.FiltersDeclined=フィルターの削除が拒否されたため、%1 のフィルターはまだ有効です。そのため %1 は削除されませんでした。アンインストーラーを再実行して確認するか、先に %1 で保護を無効にしてください。
ja.FiltersFailed=%1 のフィルターを削除できなかったため、%1 は削除されませんでした。%1 のエラー ログを確認してください。
ja.UpdateFailed=更新をインストールできませんでした。%n%n%1 を起動できません。プロジェクト ページからインストーラーをダウンロードして、もう一度実行してください。

; machine translated
ko.StartMenuShortcut=시작 메뉴 바로 가기 만들기
ko.OtherTasks=기타:
ko.InstallPortable=포터블로 설치 (설정을 프로그램 폴더에 저장)
ko.DeleteSettings=설정과 규칙도 삭제
ko.FiltersDeclined=필터 제거가 거부되어 %1의 필터가 아직 활성 상태이므로 %1이(가) 제거되지 않았습니다. 제거 프로그램을 다시 실행하여 확인하거나 먼저 %1에서 보호를 끄세요.
ko.FiltersFailed=%1의 필터를 제거할 수 없어 %1이(가) 제거되지 않았습니다. %1의 오류 로그를 확인하세요.
ko.UpdateFailed=업데이트를 설치할 수 없습니다.%n%n%1을(를) 시작할 수 없습니다. 프로젝트 페이지에서 설치 프로그램을 다운로드하여 다시 실행하세요.

; machine translated
no.StartMenuShortcut=Opprett en snarvei på Start-menyen
no.OtherTasks=Annet:
no.InstallPortable=Installer som bærbar (innstillinger i programmappen)
no.DeleteSettings=Slett også innstillinger og regler
no.FiltersDeclined=Filtrene til %1 er fortsatt aktive fordi fjerningen ble avvist, så %1 ble ikke fjernet. Kjør avinstalleringen på nytt og bekreft, eller deaktiver beskyttelsen i %1 først.
no.FiltersFailed=Filtrene til %1 kunne ikke fjernes, så %1 ble ikke fjernet. Se feilloggen til %1.
no.UpdateFailed=Oppdateringen kunne ikke installeres.%n%n%1 kan ikke startes. Last ned installasjonsprogrammet fra prosjektsiden og kjør det på nytt.

; machine translated
pl.StartMenuShortcut=Utwórz skrót w menu Start
pl.OtherTasks=Inne:
pl.InstallPortable=Instalacja przenośna (ustawienia w folderze programu)
pl.DeleteSettings=Usuń również ustawienia i reguły
pl.FiltersDeclined=Filtry programu %1 są nadal aktywne, ponieważ odmówiono ich usunięcia, dlatego program %1 nie został usunięty. Uruchom dezinstalator ponownie i potwierdź albo najpierw wyłącz ochronę w programie %1.
pl.FiltersFailed=Nie można usunąć filtrów programu %1, dlatego program %1 nie został usunięty. Sprawdź dziennik błędów programu %1.
pl.UpdateFailed=Nie można zainstalować aktualizacji.%n%nNie można uruchomić programu %1. Pobierz instalator ze strony projektu i uruchom go ponownie.

; machine translated
pt.StartMenuShortcut=Criar um atalho no menu Iniciar
pt.OtherTasks=Outras:
pt.InstallPortable=Instalar como portátil (definições na pasta do programa)
pt.DeleteSettings=Eliminar também as definições e regras
pt.FiltersDeclined=Os filtros do %1 continuam ativos porque a sua remoção foi recusada, por isso o %1 não foi removido. Execute novamente o desinstalador e confirme, ou desative primeiro a proteção no %1.
pt.FiltersFailed=Não foi possível remover os filtros do %1, por isso o %1 não foi removido. Consulte o registo de erros do %1.
pt.UpdateFailed=Não foi possível instalar a atualização.%n%nNão é possível iniciar o %1. Transfira o instalador da página do projeto e execute-o novamente.

; machine translated
ru.StartMenuShortcut=Создать ярлык в меню "Пуск"
ru.OtherTasks=Другое:
ru.InstallPortable=Портативная установка (настройки в папке программы)
ru.DeleteSettings=Также удалить настройки и правила
ru.FiltersDeclined=Фильтры %1 всё ещё активны, так как их удаление было отклонено, поэтому %1 не удалён. Запустите удаление ещё раз и подтвердите или сначала отключите защиту в %1.
ru.FiltersFailed=Не удалось удалить фильтры %1, поэтому %1 не удалён. См. журнал ошибок %1.
ru.UpdateFailed=Не удалось установить обновление.%n%nНе удаётся запустить %1. Скачайте программу установки со страницы проекта и запустите её снова.

; machine translated
sk.StartMenuShortcut=Vytvoriť odkaz v ponuke Štart
sk.OtherTasks=Ďalšie:
sk.InstallPortable=Inštalovať ako prenosnú verziu (nastavenia v priečinku programu)
sk.DeleteSettings=Odstrániť aj nastavenia a pravidlá
sk.FiltersDeclined=Filtre aplikácie %1 sú stále aktívne, pretože ich odstránenie bolo odmietnuté, preto aplikácia %1 nebola odstránená. Spustite odinštalovanie znova a potvrďte ho alebo najprv zakážte ochranu v aplikácii %1.
sk.FiltersFailed=Filtre aplikácie %1 sa nepodarilo odstrániť, preto aplikácia %1 nebola odstránená. Pozrite si denník chýb aplikácie %1.
sk.UpdateFailed=Aktualizáciu sa nepodarilo nainštalovať.%n%nAplikáciu %1 nie je možné spustiť. Stiahnite si inštalátor zo stránky projektu a spustite ho znova.

; machine translated
sl.StartMenuShortcut=Ustvari bližnjico v meniju Start
sl.OtherTasks=Drugo:
sl.InstallPortable=Prenosna namestitev (nastavitve v mapi programa)
sl.DeleteSettings=Izbriši tudi nastavitve in pravila
sl.FiltersDeclined=Filtri programa %1 so še vedno dejavni, ker je bila njihova odstranitev zavrnjena, zato program %1 ni bil odstranjen. Znova zaženite odstranjevanje in potrdite ali najprej onemogočite zaščito v programu %1.
sl.FiltersFailed=Filtrov programa %1 ni bilo mogoče odstraniti, zato program %1 ni bil odstranjen. Oglejte si dnevnik napak programa %1.
sl.UpdateFailed=Posodobitve ni bilo mogoče namestiti.%n%nPrograma %1 ni mogoče zagnati. Prenesite namestitveni program s strani projekta in ga znova zaženite.

; machine translated
es.StartMenuShortcut=Crear un acceso directo en el menú Inicio
es.OtherTasks=Otras:
es.InstallPortable=Instalación portable (configuración en la carpeta del programa)
es.DeleteSettings=Eliminar también la configuración y las reglas
es.FiltersDeclined=Los filtros de %1 siguen activos porque se rechazó su eliminación, por lo que %1 no se ha desinstalado. Ejecute de nuevo el desinstalador y confirme, o desactive primero la protección en %1.
es.FiltersFailed=No se pudieron eliminar los filtros de %1, por lo que %1 no se ha desinstalado. Consulte el registro de errores de %1.
es.UpdateFailed=No se pudo instalar la actualización.%n%nNo se puede iniciar %1. Descargue el instalador de la página del proyecto y ejecútelo de nuevo.

; machine translated
sv.StartMenuShortcut=Skapa en genväg på Start-menyn
sv.OtherTasks=Övrigt:
sv.InstallPortable=Installera portabelt (inställningar i programmappen)
sv.DeleteSettings=Ta även bort inställningar och regler
sv.FiltersDeclined=Filtren i %1 är fortfarande aktiva eftersom borttagningen avböjdes, så %1 togs inte bort. Kör avinstallationen igen och bekräfta, eller inaktivera skyddet i %1 först.
sv.FiltersFailed=Filtren i %1 kunde inte tas bort, så %1 togs inte bort. Se felloggen för %1.
sv.UpdateFailed=Uppdateringen kunde inte installeras.%n%n%1 kan inte startas. Ladda ned installationsprogrammet från projektsidan och kör det igen.

; machine translated
ta.StartMenuShortcut=தொடக்க மெனுவில் குறுக்குவழியை உருவாக்கு
ta.OtherTasks=மற்றவை:
ta.InstallPortable=கையடக்கமாக நிறுவு (அமைப்புகள் நிரல் கோப்புறையில்)
ta.DeleteSettings=அமைப்புகளையும் விதிகளையும் நீக்கு
ta.FiltersDeclined=%1 வடிகட்டிகளை அகற்றுவது மறுக்கப்பட்டதால் அவை இன்னும் செயலில் உள்ளன, எனவே %1 அகற்றப்படவில்லை. நிறுவல் நீக்கியை மீண்டும் இயக்கி உறுதிப்படுத்தவும், அல்லது முதலில் %1 இல் பாதுகாப்பை முடக்கவும்.
ta.FiltersFailed=%1 வடிகட்டிகளை அகற்ற முடியவில்லை, எனவே %1 அகற்றப்படவில்லை. %1 பிழைப் பதிவைப் பார்க்கவும்.
ta.UpdateFailed=புதுப்பிப்பை நிறுவ முடியவில்லை.%n%n%1 ஐத் தொடங்க முடியவில்லை. திட்டப் பக்கத்திலிருந்து நிறுவியைப் பதிவிறக்கி மீண்டும் இயக்கவும்.

; machine translated
th.StartMenuShortcut=สร้างทางลัดในเมนูเริ่ม
th.OtherTasks=อื่น ๆ:
th.InstallPortable=ติดตั้งแบบพกพา (เก็บการตั้งค่าในโฟลเดอร์โปรแกรม)
th.DeleteSettings=ลบการตั้งค่าและกฎด้วย
th.FiltersDeclined=ตัวกรองของ %1 ยังทำงานอยู่เนื่องจากการลบถูกปฏิเสธ จึงไม่ได้ถอนการติดตั้ง %1 ให้เรียกใช้ตัวถอนการติดตั้งอีกครั้งแล้วยืนยัน หรือปิดการป้องกันใน %1 ก่อน
th.FiltersFailed=ไม่สามารถลบตัวกรองของ %1 ได้ จึงไม่ได้ถอนการติดตั้ง %1 ดูบันทึกข้อผิดพลาดของ %1
th.UpdateFailed=ไม่สามารถติดตั้งการอัปเดตได้%n%nไม่สามารถเริ่ม %1 ได้ โปรดดาวน์โหลดโปรแกรมติดตั้งจากหน้าโครงการแล้วเรียกใช้อีกครั้ง

; machine translated
tr.StartMenuShortcut=Başlat menüsünde kısayol oluştur
tr.OtherTasks=Diğer:
tr.InstallPortable=Taşınabilir kur (ayarlar program klasöründe)
tr.DeleteSettings=Ayarları ve kuralları da sil
tr.FiltersDeclined=%1 filtreleri, kaldırılmaları reddedildiği için hâlâ etkin; bu nedenle %1 kaldırılmadı. Kaldırma programını yeniden çalıştırıp onaylayın veya önce %1 içinde korumayı devre dışı bırakın.
tr.FiltersFailed=%1 filtreleri kaldırılamadı; bu nedenle %1 kaldırılmadı. %1 hata günlüğüne bakın.
tr.UpdateFailed=Güncelleme yüklenemedi.%n%n%1 başlatılamıyor. Kurulum programını proje sayfasından indirin ve yeniden çalıştırın.

; machine translated
uk.StartMenuShortcut=Створити ярлик у меню "Пуск"
uk.OtherTasks=Інше:
uk.InstallPortable=Портативне встановлення (налаштування в теці програми)
uk.DeleteSettings=Також видалити налаштування і правила
uk.FiltersDeclined=Фільтри %1 досі активні, оскільки їх видалення було відхилено, тому %1 не видалено. Запустіть видалення ще раз і підтвердьте або спершу вимкніть захист в %1.
uk.FiltersFailed=Не вдалося видалити фільтри %1, тому %1 не видалено. Перегляньте журнал помилок %1.
uk.UpdateFailed=Не вдалося встановити оновлення.%n%nНе вдається запустити %1. Завантажте програму встановлення зі сторінки проєкту й запустіть її знову.

[Tasks]
Name: "startmenu"; Description: "{cm:StartMenuShortcut}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "portable"; Description: "{cm:InstallPortable}"; GroupDescription: "{cm:OtherTasks}"; Flags: unchecked

[Files]
#if FileExists(FilesDir + "\" + AppNameShort + "-manual.html")
Source: "{#FilesDir}\{#AppNameShort}-manual.html"; DestDir: "{app}"; Flags: ignoreversion
#endif
#if FileExists(FilesDir + "\" + AppNameShort + "-License.txt")
Source: "{#FilesDir}\{#AppNameShort}-License.txt"; DestDir: "{app}"; Flags: ignoreversion
#endif
#if FileExists(FilesDir + "\" + AppNameShort + "-THIRD-PARTY-NOTICES.txt")
Source: "{#FilesDir}\{#AppNameShort}-THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
#endif
; last: when another file cannot be replaced, the old program and its texts stay and it starts again
#if FileExists(FilesDir + "\" + AppNameShort + ".lng")
Source: "{#FilesDir}\{#AppNameShort}.lng"; DestDir: "{app}"; Flags: ignoreversion
#endif
Source: "{#FilesDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: startmenu; Check: not IsUpdateMode
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon; Check: not IsUpdateMode

; not installed by setup: a debug file put next to the exe by hand
[InstallDelete]
Type: files; Name: "{app}\{#AppNameShort}.pdb"

[UninstallDelete]
Type: files; Name: "{app}\{#AppNameShort}.pdb"
; Inno removes only folders that it created itself, this one comes from PrepareToInstall
Type: dirifempty; Name: "{app}"; Check: IsAppDirCreated

[Run]
; update mode starts the program from CurStepChanged instead, after every file is in place
Filename: "{app}\{#AppExe}"; Parameters: "{code:PortableSwitch}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: postinstall nowait skipifsilent runascurrentuser; Check: MarkerWriteSucceeded and not IsUpdateMode

[Code]
const
  SYNCHRONIZE = $00100000;
  PROCESS_QUERY_LIMITED_INFORMATION = $1000;
  WAIT_OBJECT_0 = 0;
  LINE_FIXED = '{#MarkerName}-fixed';
  LINE_MOVING = '{#MarkerName}-moving';
  MOVEFILE_REPLACE_EXISTING = 1;
  MOVEFILE_WRITE_THROUGH = 8;
  ERROR_CANCELLED = 1223;
  CLOSE_GRACE_MS = 15000;
  LATE_CLOSE_MS = 5000;
  START_WAIT_MS = 30000;
  START_STABLE_MS = 3000;
  RUN_KEY = 'Software\Microsoft\Windows\CurrentVersion\Run';
  SDDL_REVISION_1 = 1;
  // the rights of the data folder (R_APP_DATADIRECTORY_SDDL in src/lib/rapp.c) without the owner:
  // SYSTEM and administrators full, users read
  PROGRAM_DIR_SDDL = 'D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)';
  // the proof that the program created the data folder (r_app_writeproof in src/lib/rapp.c)
  PROOF_KEY = 'SOFTWARE\{#AppNameShort}';
  PROOF_VALUE = 'DataFolderId';

type
  TSecurityAttributes = record
    nLength: Cardinal;
    // Pascal Script packs records; the 64-bit pointer sits at offset 8
    Padding1: Cardinal;
    lpSecurityDescriptor: NativeInt;
    bInheritHandle: Integer;
    Padding2: Cardinal;
  end;

function OpenMutexW(DesiredAccess: Cardinal; InheritHandle: Integer; Name: String): THandle;
  external 'OpenMutexW@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): Integer;
  external 'CloseHandle@kernel32.dll stdcall';
function OpenProcess(DesiredAccess: Cardinal; InheritHandle: Integer; ProcessId: Cardinal): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function QueryFullProcessImageNameW(Process: THandle; Flags: Cardinal; ExeName: String; var Size: Cardinal): Integer;
  external 'QueryFullProcessImageNameW@kernel32.dll stdcall';
function WaitForSingleObject(Handle: THandle; Milliseconds: Cardinal): Cardinal;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function FindWindowExW(Parent, ChildAfter: HWND; ClassName, WindowName: NativeInt): HWND;
  external 'FindWindowExW@user32.dll stdcall';
function GetPropW(Wnd: HWND; Name: String): THandle;
  external 'GetPropW@user32.dll stdcall';
function GetWindowThreadProcessId(Wnd: HWND; var ProcessId: Cardinal): Cardinal;
  external 'GetWindowThreadProcessId@user32.dll stdcall';
function RegisterWindowMessageW(Name: String): Cardinal;
  external 'RegisterWindowMessageW@user32.dll stdcall';
function PostMessageW(Wnd: HWND; Msg: Cardinal; WParam: WPARAM; LParam: LPARAM): Integer;
  external 'PostMessageW@user32.dll stdcall';
function MoveFileExW(ExistingName, NewName: String; Flags: Cardinal): Integer;
  external 'MoveFileExW@kernel32.dll stdcall';
function SetFileAttributesW(FileName: String; Attributes: Cardinal): Integer;
  external 'SetFileAttributesW@kernel32.dll stdcall';
function CreateDirectoryW(PathName: String; var Attributes: TSecurityAttributes): Integer;
  external 'CreateDirectoryW@kernel32.dll stdcall';
function LocalFree(Mem: NativeInt): NativeInt;
  external 'LocalFree@kernel32.dll stdcall';
function ConvertStringSecurityDescriptorToSecurityDescriptorW(Sddl: String; Revision: Cardinal; var Descriptor: NativeInt; Size: NativeInt): Integer;
  external 'ConvertStringSecurityDescriptorToSecurityDescriptorW@advapi32.dll stdcall';

var
  DeleteSettings: Boolean;
  IsNewAppDir: Boolean;
  MarkerWriteFailed: Boolean;
  // folder the tasks were last preselected for, so going back and forth keeps the user's choice
  PortablePresetDir: String;
  // the folder held the program before this install (PrepareToInstall)
  HadProgram: Boolean;
  // the program that this setup has asked to close
  ClosingProcess: THandle;
  ClosingExePath: String;
  IsPortableSwitch: Boolean;
  IsInstalled: Boolean;

function MarkerWriteSucceeded: Boolean;
begin
  Result := not MarkerWriteFailed;
end;

function GetCustomSetupExitCode: Integer;
begin
  if MarkerWriteFailed then
    Result := 10
  else
    Result := 0;
end;

#include "same_path.iss"

function HasParam(const Name: String): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), Name) = 0 then
    begin
      Result := True;
      Exit;
    end;
end;

function IsUpdateMode: Boolean;
begin
  Result := HasParam('/UPDATE');
end;

#include "portable_marker.iss"

// for a program that ran with -portable: without portable.dat the switch alone says where its data is
function PortableSwitch(Param: String): String;
begin
  if IsPortableSwitch and IsSamePath(ClosingExePath, ExpandConstant('{app}\{#AppExe}')) and not FileExists(PortableMarkerPath) then
    Result := '-portable'
  else
    Result := '';
end;

// Uninstallable and CreateUninstallRegKey use this too; Inno evaluates them after the wizard
function IsPortableInstall: Boolean;
begin
  if IsUpdateMode then
    Result := IsPortableMarker(PortableMarkerPath)
  else if WizardSilent then
    Result := IsPortableMarker(PortableMarkerPath) or WizardIsTaskSelected('portable')
  else
    Result := WizardIsTaskSelected('portable');
end;

function IsAppRunning: Boolean;
var
  Mutex: THandle;
begin
  // the program holds Global\<name> machine-wide
  Mutex := OpenMutexW(SYNCHRONIZE, 0, 'Global\{#AppNameShort}');
  Result := Mutex <> 0;
  if Result then
    CloseHandle(Mutex);
end;

function GetProcessPath(Process: THandle): String;
var
  Size: Cardinal;
begin
  Size := 1024;
  SetLength(Result, Size);
  if QueryFullProcessImageNameW(Process, 0, Result, Size) <> 0 then
    SetLength(Result, Size)
  else
    Result := '';
end;

function CloseRunningApp(const ExePath: String): Boolean;
var
  Wnd: HWND;
  ProcessId: Cardinal;
  Process: THandle;
  ProcessPath: String;
  Done: Boolean;
begin
  Result := True;
  if not IsAppRunning then
    Exit;

  Result := False;
  Done := False;
  Wnd := 0;

  repeat
    Wnd := FindWindowExW(0, Wnd, 0, 0);

    if (Wnd <> 0) and (GetPropW(Wnd, '{#AppNameShort}') <> 0) then
    begin
      ProcessId := 0;
      GetWindowThreadProcessId(Wnd, ProcessId);
      Process := OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION or SYNCHRONIZE, 0, ProcessId);

      if Process <> 0 then
      begin
        ProcessPath := GetProcessPath(Process);
        if IsSamePath(ProcessPath, ExePath) then
        begin
          Log('Closing ' + ExePath);
          IsPortableSwitch := GetPropW(Wnd, '{#AppNameShort}PortableSwitch') <> 0;
          PostMessageW(Wnd, RegisterWindowMessageW('{#AppNameShort}CloseForUpdate'), 0, 0);

          Result := WaitForSingleObject(Process, CLOSE_GRACE_MS) = WAIT_OBJECT_0;
          if not Result then
            Log('The running app did not close; stopping before changing files');

          Done := True;
        end
        else if ProcessPath <> '' then
          Result := True;

        if Done then
        begin
          if ClosingProcess <> 0 then
            CloseHandle(ClosingProcess);
          ClosingProcess := Process;
          ClosingExePath := ExePath;
        end
        else
          CloseHandle(Process);
      end;
    end;
  until (Wnd = 0) or Done;

  if not Done and not IsAppRunning then
    Result := True;
end;

function IsAppDirCreated: Boolean;
begin
  Result := IsNewAppDir;
end;

function CreateSecureDir(const Folder, Sddl: String): Boolean;
var
  Attributes: TSecurityAttributes;
  Descriptor: NativeInt;
begin
  Result := False;

  if ConvertStringSecurityDescriptorToSecurityDescriptorW(Sddl, SDDL_REVISION_1, Descriptor, 0) = 0 then
  begin
    Log('Could not convert the rights of ' + Folder + ': ' + SysErrorMessage(DLLGetLastError));
    Exit;
  end;

  Attributes.nLength := 24;
  Attributes.lpSecurityDescriptor := Descriptor;
  Attributes.bInheritHandle := 0;
  Result := CreateDirectoryW(Folder, Attributes) <> 0;

  if not Result then
    Log('Could not create ' + Folder + ': ' + SysErrorMessage(DLLGetLastError));

  LocalFree(Descriptor);
end;

// Outside Program Files a new folder usually inherits the right to change it for every user, who could
// then replace the program that runs elevated. Missing folders above it get the same rights.
function CreateProgramDir(const Folder: String): Boolean;
var
  Parent: String;
begin
  Result := DirExists(Folder);
  if Result then
    Exit;

  Parent := ExtractFileDir(Folder);
  if (Parent <> '') and (Parent <> Folder) and not CreateProgramDir(Parent) then
    Exit;

  Result := CreateSecureDir(Folder, PROGRAM_DIR_SDDL);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  AppDir: String;
begin
  AppDir := RemoveBackslashUnlessRoot(ExpandConstant('{app}'));
  HadProgram := FileExists(AddBackslash(AppDir) + '{#AppExe}');
  IsNewAppDir := False;
  Result := MarkerProblem;
  if Result <> '' then
    Exit;
  if not CloseRunningApp(ExpandConstant('{app}\{#AppExe}')) then
    Result := SetupMessage(msgErrorCloseApplications)
  else if not IsPortableInstall and not DirExists(AppDir) then
  begin
    IsNewAppDir := CreateProgramDir(AppDir);
    if not IsNewAppDir then
      Result := FmtMessage(SetupMessage(msgErrorCreatingDir), [AppDir]);
  end;
end;

// "!" unticks a task in WizardSelectTasks
function TaskState(const Name: String; IsSelected: Boolean): String;
begin
  if IsSelected then
    Result := Name
  else
    Result := '!' + Name;
end;

// silent installs never show the tasks page and keep their /TASKS
procedure CurPageChanged(CurPageID: Integer);
var
  Dir: String;
  IsPortable: Boolean;
begin
  if (CurPageID <> wpSelectTasks) or WizardSilent then
    Exit;

  Dir := WizardDirValue;

  if IsSamePath(Dir, PortablePresetDir) then
    Exit;

  if not CanPreselectPortable(AddBackslash(Dir) + 'portable.dat', IsPortable) then
    Exit;

  PortablePresetDir := Dir;

  if not FileExists(AddBackslash(Dir) + '{#AppExe}') then
  begin
    WizardSelectTasks('startmenu,desktopicon,!portable');
    Exit;
  end;

  WizardSelectTasks(TaskState('portable', IsPortable));
  WizardSelectTasks(TaskState('startmenu', FileExists(ExpandConstant('{autoprograms}\{#AppName}.lnk'))));
  WizardSelectTasks(TaskState('desktopicon', FileExists(ExpandConstant('{autodesktop}\{#AppName}.lnk'))));
end;

procedure RemoveInstalledUninstaller;
var
  Key, Location, UninstallExe: String;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + ExpandConstant('{#SetupSetting("AppId")}') + '_is1';

  if not RegQueryStringValue(HKLM64, Key, 'InstallLocation', Location) then
    Exit;

  if not IsSamePath(RemoveBackslash(Location), RemoveBackslash(ExpandConstant('{app}'))) then
    Exit;

  if RegQueryStringValue(HKLM64, Key, 'UninstallString', UninstallExe) then
  begin
    UninstallExe := RemoveQuotes(UninstallExe);

    if IsSamePath(ExtractFileDir(UninstallExe), RemoveBackslash(ExpandConstant('{app}'))) then
    begin
      DeleteFile(UninstallExe);
      DeleteFile(ChangeFileExt(UninstallExe, '.dat'));
      DeleteFile(ChangeFileExt(UninstallExe, '.msg'));
    end;
  end;

  if RegDeleteKeyIncludingSubkeys(HKLM64, Key) then
    Log('Removed the uninstaller of the installed copy in ' + ExpandConstant('{app}'))
  else
    Log('Could not remove HKEY_LOCAL_MACHINE\' + Key);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  IsPortable, IsSwitch: Boolean;
begin
  if (CurStep <> ssPostInstall) or MarkerWriteFailed then
    Exit;

  IsInstalled := True;

  if IsUpdateMode then
  begin
    // last action of the update: every file, the language file included, is in place
    if not Exec(ExpandConstant('{app}\{#AppExe}'), PortableSwitch(''), ExpandConstant('{app}'), SW_SHOWNORMAL, ewNoWait, ResultCode) then
      Log('Could not start {#AppExe}: ' + SysErrorMessage(ResultCode));
    Exit;
  end;

  IsPortable := IsPortableInstall;
  // portable.dat without an own line would make the installed copy portable
  IsSwitch := (not IsPortable) and IsPortableMarker(PortableMarkerPath);

  if IsPortable then
  begin
    // a missing file is created empty, an own line goes
    MakePortable(PortableMarkerPath);

    if not MarkerWriteFailed then
      RemoveInstalledUninstaller;
  end
  else if IsSwitch and HadProgram then
  begin
    // a portable copy becomes an installed one. The line stays until the program has asked
    // about the data in the program folder and turned it into <name>-fixed
    SetMarkerLine(PortableMarkerPath, LINE_MOVING);
  end
  else if IsSwitch then
  begin
    // No executable existed here before installation, so skip the takeover prompt.
    SetMarkerLine(PortableMarkerPath, LINE_FIXED);
  end;
end;

// Started means that the program holds its mutex and still does so a moment later.
function StartAppAgain: Boolean;
var
  Params: String;
  ResultCode, Waited: Integer;
begin
  Params := '';
  if IsPortableSwitch then
    Params := '-portable ';
  if WizardSilent then
    Params := Params + '-minimized';

  Result := Exec(ClosingExePath, Params, ExtractFileDir(ClosingExePath), SW_SHOWNORMAL, ewNoWait, ResultCode);
  if not Result then
  begin
    Log('Could not start ' + ClosingExePath + ': ' + SysErrorMessage(ResultCode));
    Exit;
  end;

  Waited := 0;

  while not IsAppRunning and (Waited < START_WAIT_MS) do
  begin
    Sleep(100);
    Waited := Waited + 100;
  end;

  Sleep(START_STABLE_MS);
  Result := IsAppRunning;
  if not Result then
    Log(ClosingExePath + ' started but does not keep running');
end;

// Runs after a failed or cancelled installation as well. Only a program that this setup has closed is
// started again.
procedure DeinitializeSetup;
var
  Text: String;
begin
  if (ClosingProcess = 0) or (IsInstalled and not MarkerWriteFailed) then
    Exit;

  // it may still end after setup has given up on it
  if (WaitForSingleObject(ClosingProcess, LATE_CLOSE_MS) <> WAIT_OBJECT_0) or IsAppRunning then
    Exit;

  Log('The installation was not completed; starting ' + ClosingExePath + ' again');

  if StartAppAgain then
    Exit;

  Text := FmtMessage(CustomMessage('UpdateFailed'), ['{#AppName}']);
  Log(Text);
  if not WizardSilent then
    SuppressibleMsgBox(Text, mbError, MB_OK, IDOK);
end;

#include "confirm_uninstall.iss"

// Inno Setup asks "Are you sure ...?" itself unless the uninstaller runs silently, so the
// interactive run asks here and starts the uninstaller again with /SILENT.
function InitializeUninstall: Boolean;
var
  DeleteChecked: Boolean;
  Params: String;
  ResultCode: Integer;
begin
  Result := UninstallSilent;
  if Result then
    Exit;
  if not ConfirmUninstall(True, DeleteChecked) then
    Exit;
  Params := '/SILENT /CONFIRMED';
  if DeleteChecked then
    Params := Params + ' /DELETESETTINGS';
  if not Exec(ExpandConstant('{uninstallexe}'), Params, '', SW_SHOW, ewNoWait, ResultCode) then
    MsgBox(SysErrorMessage(ResultCode), mbError, MB_OK);
end;

procedure RemoveFilters;
var
  ExePath: String;
  ResultCode: Integer;
begin
  ExePath := ExpandConstant('{app}\{#AppExe}');

  if not Exec(ExePath, '-uninstall', ExpandConstant('{app}'), SW_SHOWNORMAL, ewWaitUntilTerminated, ResultCode) then
  begin
    Log('Could not start ' + ExePath + ' -uninstall: ' + SysErrorMessage(ResultCode));
    SuppressibleMsgBox(FmtMessage(CustomMessage('FiltersFailed'), ['{#AppName}']), mbError, MB_OK, IDOK);
    Abort;
  end;

  Log(Format('%s -uninstall ended with %d', [ExePath, ResultCode]));

  if ResultCode = 0 then
    Exit;

  // Use SuppressibleMsgBox so /SUPPRESSMSGBOXES can suppress the message
  // when uninstalling under SYSTEM without an interactive desktop.
  if ResultCode = ERROR_CANCELLED then
    SuppressibleMsgBox(FmtMessage(CustomMessage('FiltersDeclined'), ['{#AppName}']), mbInformation, MB_OK, IDOK)
  else
    SuppressibleMsgBox(FmtMessage(CustomMessage('FiltersFailed'), ['{#AppName}']), mbError, MB_OK, IDOK);

  Log('The filters are still installed, the uninstall stops');
  Abort;
end;

// the uninstaller may run under another administrator account than the user who switched the
// autostart on, so every loaded hive is searched; a value of a signed-out account stays
procedure RemoveAutostarts;
var
  Hives: TArrayOfString;
  ExePath, Key, Value: String;
  I: Integer;
begin
  ExePath := ExpandConstant('{app}\{#AppExe}');

  if not RegGetSubkeyNames(HKU64, '', Hives) then
    Exit;

  for I := 0 to GetArrayLength(Hives) - 1 do
  begin
    Key := Hives[I] + '\' + RUN_KEY;

    if RegQueryStringValue(HKU64, Key, '{#AppNameShort}', Value) and IsRunValueFor(Value, ExePath) then
      if not RegDeleteValue(HKU64, Key, '{#AppNameShort}') then
        Log('Could not remove the autostart under HKEY_USERS\' + Key);
  end;
end;

// only an action that starts a program has a path; anyone may register a task with another one
function IsStartTaskOf(const Task: Variant; const ExePath: String): Boolean;
var
  Actions: Variant;
  Path: String;
  I: Integer;
begin
  Result := False;
  Actions := Task.Definition.Actions;

  for I := 1 to Actions.Count do
  try
    Path := Actions.Item(I).Path;
    Result := Result or IsSamePath(RemoveQuotes(Trim(Path)), ExePath);
  except
    Log('Skipped an action of a start task: ' + GetExceptionMessage);
  end;
end;

// The "start without UAC prompt" tasks of this exe (src/app/skipuac.c). Not through PowerShell, which
// would load code named by environment variables of the user.
procedure RemoveElevatedStartTasks(const ExePath: String);
var
  Service, Folder, Tasks, Task: Variant;
  Prefix, TaskName: String;
  I: Integer;
begin
  Prefix := Lowercase('{#AppNameShort} Elevated Start (');

  try
    Service := CreateOleObject('Schedule.Service');
    Service.Connect;
    Folder := Service.GetFolder('\');
    Tasks := Folder.GetTasks(1);

    for I := Tasks.Count downto 1 do
    try
      Task := Tasks.Item(I);
      TaskName := Task.Name;

      if (Pos(Prefix, Lowercase(TaskName)) = 1) and IsStartTaskOf(Task, ExePath) then
        Folder.DeleteTask(TaskName, 0);
    except
      Log('Could not remove an elevated start task: ' + GetExceptionMessage);
    end;
  except
    Log('Could not remove the elevated start tasks: ' + GetExceptionMessage);
  end;
end;

procedure RemoveSystemEntries;
begin
  RemoveAutostarts;
  RegDeleteValue(HKLM64, RUN_KEY, '{#AppNameShort}');
  RemoveElevatedStartTasks(ExpandConstant('{app}\{#AppExe}'));
end;

// the same list as core/datalocation.c. The folders backup, blocklist, dumps and logs are shared with
// the other portable programs of the folder: only the files of this program go ("<name>-..." or "<name>....")
procedure DeleteDataItem(Name: String);
var
  Path: String;
begin
  Path := ExpandConstant('{app}\') + Name;

  if DirExists(Path) then
    DelTree(Path, True, True, True)
  else
    DeleteFile(Path);
end;

function IsOwnFileName(const Name: String): Boolean;
var
  Prefix: String;
begin
  Prefix := Lowercase(Copy(Name, 1, Length('{#AppNameShort}') + 1));
  Result := (Prefix = '{#AppNameShort}-') or (Prefix = '{#AppNameShort}.');
end;

procedure DeleteOwnFiles(Name: String);
var
  Folder, Path: String;
  FindRec: TFindRec;
begin
  Folder := ExpandConstant('{app}\') + Name;

  if FindFirst(Folder + '\*', FindRec) then
  try
    repeat
      Path := Folder + '\' + FindRec.Name;

      if (FindRec.Name = '.') or (FindRec.Name = '..') or not IsOwnFileName(FindRec.Name) then
        Continue;

      if (FindRec.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then
        DelTree(Path, True, True, True)
      else
      begin
        SetFileAttributesW(Path, FILE_ATTRIBUTE_NORMAL);
        DeleteFile(Path);
      end;
    until not FindNext(FindRec);
  finally
    FindClose(FindRec);
  end;

  RemoveDir(Folder);
end;

procedure DeleteProgramFolderData;
begin
  DeleteDataItem('{#AppNameShort}.ini');
  DeleteDataItem('{#AppNameShort}.ini.lkg');
  DeleteDataItem('{#AppNameShort}-rules.xml');
  DeleteDataItem('{#AppNameShort}-rules.xml.lkg');
  DeleteOwnFiles('backup');
  DeleteOwnFiles('blocklist');
  DeleteOwnFiles('dumps');
  DeleteOwnFiles('logs');
  DeleteDataItem('{#AppNameShort}-datalocation.tmp');
  DeleteDataItem('{#AppNameShort}-migration');

  // Keep the empty marker: deleting it after the locked update could lose another writer's line.
  if FileExists(PortableMarkerPath) then
    SetMarkerLine(PortableMarkerPath, '');

  RemoveDir(ExpandConstant('{app}'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  case CurUninstallStep of
    usUninstall:
      begin
        while not CloseRunningApp(ExpandConstant('{app}\{#AppExe}')) do
        begin
          Log('Uninstall stopped before filter removal: the running app did not close');
          if SuppressibleMsgBox(FmtMessage(SetupMessage(msgUninstallAppRunningError), ['{#AppName}']), mbError, MB_OKCANCEL, IDCANCEL) <> IDOK then
            Abort;
        end;
        RemoveFilters;

        DeleteSettings := HasParam('/DELETESETTINGS');

        RemoveSystemEntries;
      end;
    usPostUninstall:
      if DeleteSettings then
      begin
        DelTree(ExpandConstant('{commonappdata}\{#AppNameShort}'), True, True, True);
        RegDeleteValue(HKLM64, PROOF_KEY, PROOF_VALUE);
        RegDeleteKeyIfEmpty(HKLM64, PROOF_KEY);
        DeleteProgramFolderData;
      end;
    usDone:
      if HasParam('/CONFIRMED') then
        if FileExists(ExpandConstant('{app}\{#AppExe}')) then
          MsgBox(FmtMessage(SetupMessage(msgUninstalledMost), ['{#AppName}']), mbInformation, MB_OK)
        else
          MsgBox(FmtMessage(SetupMessage(msgUninstalledAll), ['{#AppName}']), mbInformation, MB_OK);
  end;
end;
