# Componenti e canvas UI

## Scopo
Limitare gli effetti di import ed espansione dei componenti e dei cambi di canvas.

## Funzionamento
L'espansione usa token del lexer, senza interpretare stringhe o commenti come direttive.
Le sostituzioni visitano al massimo 64 livelli e controllano la dimensione risultante.
Stage 0 applica i limiti SourceLimits e limita la raccolta a 64 file canonici.
Gli import raccolti dal preprocessore Rust devono rimanere sotto la directory radice.
Il self-hosted limita il sorgente espanso a 1 MiB e controlla ogni aggiunta al risultato.
Il framebuffer accetta al massimo 4096 per 4096 pixel, con moltiplicazioni size_t.
La conversione delle coordinate del mouse usa prodotti int64_t e dimensioni client positive.
Resize e disegno avvengono sul thread UI, durante il normale ciclo degli eventi Win32.
Il runtime C esistente isola accessi al framebuffer e chiamate Win32.
Entrambe le copie del runtime ricevono gli stessi aggiornamenti della gestione del canvas.

## Anteprima
Il compilatore ha un timeout e stdout/stderr vengono drenati asincronamente.
Ogni generazione usa un eseguibile distinto; i file precedenti sono rimossi dopo la chiusura.
La rimozione verifica che i percorsi appartengano alla directory di questa anteprima.
Il processo precedente viene sostituito dopo una compilazione riuscita.
L'applicazione eseguita mantiene le normali capacità di file/processi del linguaggio.

## Confini
Gli import del self-hosted conservano le limitazioni già presenti nel caricatore.
I limiti non costituiscono una misura del picco di memoria o una prova universale di sicurezza.
Le posizioni successive all'espansione possono riferirsi al sorgente composto.
Fuzzing del nuovo preprocessore e misure del picco di memoria restano da eseguire.
