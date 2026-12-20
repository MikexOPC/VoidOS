# Termini dell'editor

## Scopo
Definire i termini condivisi da estensione, strumenti di verifica e documentazione.

## Termini
- Language ID: identificatore con cui VS Code registra un linguaggio; qui hpl e hpls.
- TextMate: formato di grammatica per suddividere il sorgente in token destinati alla colorazione.
- Scope TextMate: etichetta del token o del contesto visivo, distinta dallo scope delle variabili HPL.
- Oniguruma: motore di espressioni regolari impiegato dal tokenizer TextMate di VS Code.
- Tokenizer: componente che assegna token e scope alle righe del sorgente.
- VSIX: pacchetto installabile di un'estensione, con manifest e contenuti.
- ASAR: archivio usato da Electron per distribuire file dell'applicazione.
- Analyzer: componente che esamina struttura, nomi e tipi per fornire strumenti dell'editor.

- Preview Live è il comando che avvia il monitoraggio con ricompilazione e riavvio della UI.
- Toolchain indica la cartella con compilatore, runtime e script di anteprima HPL.

## Confini
I termini dell'editor non modificano la grammatica o la semantica HPL.
