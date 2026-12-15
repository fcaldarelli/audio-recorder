# AudioRecorder

Registratore audio MP3 leggero e multipiattaforma (Windows, macOS, Linux), scritto in C++17.

- VU meter stereo (L/R) con indicatore di picco e di saturazione (CLIP)
- Scelta della scheda audio di ingresso e regolazione del livello di ingresso
- Codifica MP3 con LAME: CBR / ABR / VBR, bitrate, qualità, frequenza, stereo/joint/mono
- File MP3 scritti su disco in tempo reale; **nuovo file a ogni ora piena**
- Cartelle giornaliere e nomi dei file con formato personalizzabile
- Avvio automatico della registrazione all'apertura e avvio automatico con il sistema
- Windows: registrazione anche all'accensione del PC senza accesso utente (attività pianificata)
- Icona nella barra di sistema (rossa durante la registrazione) e avvio ridotto a icona
- Configurazione in un file di testo leggibile (`AudioRecorder.ini`) nella cartella del programma
- Una sola istanza per cartella: lo stesso eseguibile non si avvia due volte dalla stessa cartella,
  mentre copie in cartelle diverse funzionano in parallelo, ognuna con la propria configurazione
- Titolo della finestra e del tooltip dell'icona configurabile, per distinguere le diverse copie

## Dipendenze

Scaricate e compilate staticamente da CMake (nessuna installazione richiesta):

| Libreria | Uso | Licenza |
|---|---|---|
| [LAME 3.100](https://lame.sourceforge.io/) | codifica MP3 | LGPL |
| [miniaudio](https://miniaud.io/) | cattura audio (WASAPI, CoreAudio, PulseAudio/ALSA) | Public domain / MIT-0 |
| [FLTK 1.4](https://www.fltk.org/) | interfaccia grafica | LGPL con eccezione per il linking statico |

Gli eseguibili risultanti sono singoli file senza DLL/librerie da distribuire
(circa 1,5–2 MB per architettura; 3 MB il binario macOS universal).

> LAME è LGPL: distribuendo il programma con LAME linkato staticamente è necessario
> rendere disponibili i sorgenti (o i file oggetto) per permettere il re-linking.

## Compilazione

Requisiti: CMake ≥ 3.21 e un compilatore C++17 (MSVC 2019+, Xcode/clang, GCC 9+).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Su Linux servono gli header X11:

```sh
sudo apt install libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev \
                 libxrender-dev libxfixes-dev libfontconfig1-dev libfreetype-dev
```

Su macOS per un binario universal (Apple Silicon + Intel):
`-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

Su Windows per la versione a 32 bit: `-A Win32` (64 bit: `-A x64`).
Per far funzionare l'eseguibile anche su Windows 7/8 va compilato con Visual Studio 2022
(toolset v143): il runtime di Visual Studio 2026 richiede Windows 10 o successivo.

Versione dell'applicazione (predefinita in `CMakeLists.txt`): `-DAPP_VERSION_STRING=1.1.0`.
Nelle build da tag la CI la ricava dal tag stesso.

Risultato:
- Windows: `build/Release/AudioRecorder.exe`
- macOS: `build/AudioRecorder.app`
- Linux: `build/AudioRecorder`

## Build automatiche (GitHub Actions)

`.github/workflows/build.yml` compila per Windows x64, Windows x86 (32 bit), macOS universal e
Linux x64 a ogni tag `v*` e pull request (o manualmente); i pacchetti sono scaricabili dagli
*artifacts* dell'esecuzione. Il nome dei pacchetti contiene la versione ricavata dal tag
(es. `v1.1.0` → `AudioRecorder-v_1_1_0-windows-x64.zip`), oppure `dev_<commit>` se non c'è un tag.
Creando un tag `v*` (es. `git tag v1.1.0 && git push --tags`) viene pubblicata una GitHub Release
con tutti i pacchetti allegati.

## Utilizzo

### Schermata principale
- **Ingresso**: scheda audio da cui registrare (il pulsante ↻ aggiorna l'elenco).
- **VU meter**: livello di picco in dBFS per i canali sinistro e destro.
- **Livello**: guadagno software da −40 a +20 dB (0 dB = segnale invariato), applicato sia al
  VU meter sia alla registrazione.
- **Avvia/Ferma registrazione**; nella barra di stato: durata e file in scrittura.

Se la scheda audio viene scollegata durante la registrazione, il programma riprova ad aprirla ogni
2 secondi e continua a scrivere nello stesso file appena torna disponibile.

### Impostazioni
- Scheda audio predefinita (usata all'avvio)
- Codifica MP3: modalità, bitrate, qualità VBR, frequenza, canali, qualità dell'algoritmo
- Cartella di destinazione, formato della cartella giornaliera e del nome del file
- Avvio automatico della registrazione / avvio con il sistema

### Segnaposto per cartella e nome file

| Segnaposto | Significato | Esempio |
|---|---|---|
| `%Y` | anno (4 cifre) | 2026 |
| `%y` | anno (2 cifre) | 26 |
| `%M` | mese | 12 |
| `%D` | giorno | 05 |
| `%h` | ora (00–23) | 14 |
| `%m` | minuti | 07 |
| `%s` | secondi | 09 |
| `%%` | il carattere `%` | % |

Esempi: cartella `%Y%M%D` → `20261205`; cartella `%Y/%M/%D` → `2026/12/05` (sottocartelle);
file `%Y%M%D_%h%m%s.mp3` → `20261205_140709.mp3`.

Il primo file prende la data/ora di avvio della registrazione; i successivi vengono creati
all'ora piena (es. `20261205_150000.mp3`), nella cartella del giorno corrente.

### Icona nella barra di sistema
L'icona è grigia a riposo e rossa durante la registrazione. Clic sinistro: mostra la finestra
(su macOS apre il menu); clic destro: menu con *Mostra finestra*, *Avvia/Ferma registrazione*, *Esci*.

- **Avvia ridotto a icona**: all'avvio compare solo l'icona, senza finestra.
- **Chiudendo la finestra resta nella barra di sistema** (attivo per impostazione predefinita):
  il pulsante di chiusura nasconde la finestra e la registrazione continua; per uscire usare
  *Esci* dal menu dell'icona.

| Sistema | Implementazione |
|---|---|
| Windows | area di notifica (`Shell_NotifyIcon`) |
| macOS | barra dei menu (`NSStatusItem`) |
| Linux | system tray XEmbed (X11): XFCE, KDE Plasma, MATE, Cinnamon, LXQt, i3bar/polybar... Su GNOME serve l'estensione *AppIndicator and KStatusNotifierItem Support*. |

Se la barra di sistema non è disponibile, "avvia ridotto a icona" riduce la finestra nella barra
delle applicazioni e la chiusura della finestra termina il programma (con conferma se si sta
registrando). Su Linux, se il pannello si avvia dopo il programma (o viene riavviato), l'icona
viene agganciata automaticamente appena è disponibile.

### Avvio con il sistema
Quando l'opzione è attiva il programma viene registrato per l'avvio all'accesso dell'utente
con l'argomento `--autostart`, che avvia subito la registrazione con la configurazione salvata.
Ogni cartella del programma ha la propria voce (`<id>` è ricavato dal percorso della cartella),
così più copie in cartelle diverse si avviano tutte:
- Windows: valore `AudioRecorder-<id>` nella chiave `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`
- macOS: `~/Library/LaunchAgents/com.github.audiorecorder.<id>.plist`
- Linux: `~/.config/autostart/audiorecorder-<id>.desktop`

### Registrazione all'accensione del PC, senza accesso (Windows)
Con l'opzione *"Registra all'accensione del PC anche senza accesso"* il programma crea
un'attività pianificata `AudioRecorder-<id>`, una per cartella. L'attività gira con l'account
SYSTEM e parte all'avvio del sistema con 30 secondi di ritardo. Per attivarla o disattivarla
Windows chiede la conferma di amministratore (UAC).

- All'accensione il programma parte in background, senza finestra né icona, e registra con la
  configurazione della cartella. Se la scheda audio non è pronta o si scollega, riprova da solo.
- Quando un utente apre il programma (anche con l'avvio automatico all'accesso), la copia
  visibile subentra: quella in background chiude il file e la registrazione prosegue nella
  copia visibile, con una pausa di 1-2 secondi e un nuovo file.
- Quando la copia visibile termina (disconnessione dell'utente o *Esci*), quella in background
  riprende a registrare. Per fermare del tutto la registrazione va disattivata l'opzione.
- La copia in background scrive un registro in `AudioRecorder-background.log`, nella cartella
  del programma.
- L'account SYSTEM non può scrivere su cartelle di rete o unità mappate: la cartella di
  destinazione deve essere su un disco locale.

### File di configurazione
`AudioRecorder.ini` viene creato al primo avvio nella cartella dell'eseguibile
(su macOS nella cartella che contiene `AudioRecorder.app`). È un file di testo commentato,
modificabile anche a mano a programma chiuso. La cartella deve essere scrivibile dall'utente:
su Windows evitare quindi `C:\Program Files`.

### Note per macOS
- Al primo avvio macOS chiede il permesso di accesso al microfono. La build firma l'intero bundle
  (`com.github.audiorecorder`), così il permesso viene ricordato.
- Con la firma ad-hoc predefinita il permesso è legato al singolo binario: dopo ogni ricompilazione
  macOS lo richiede una volta. Per evitarlo, firmare con un proprio certificato:
  `cmake -B build -DMACOS_CODESIGN_IDENTITY="Apple Development: Nome Cognome (TEAMID)"`
  (l'elenco si ottiene con `security find-identity -v -p codesigning`).
- Se il permesso continua a essere richiesto, azzerarlo con
  `tccutil reset Microphone com.github.audiorecorder` e riavviare l'app.
- I pacchetti delle Actions sono firmati solo ad-hoc (non notarizzati): dopo il download eseguire
  `xattr -cr AudioRecorder.app` oppure aprire con clic destro → Apri.
