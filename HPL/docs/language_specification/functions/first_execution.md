# Prima esecuzione con output

## Scopo e regole approvate
Run verifica il programma prima di eseguirlo e richiede un solo int main().
Esegue il nucleo bool e interi con scope, funzioni, return, if, while, for, break e continue.
Print restituisce void e richiede il formato letterale come primo argomento.
%d accetta qualsiasi tipo intero; %s accetta string; %% non consuma argomenti.
Il numero di argomenti deve coincidere con i segnaposto che consumano valori.
Escape: \n è nuova riga, \" è doppio apice e \\ è backslash; altri escape sono errori.
L'ordine di valutazione e il cortocircuito seguono le regole già approvate.
Overflow, divisione per zero e limiti delle risorse producono diagnostiche, senza wrapping.

## Esempio valido
int main() { print("ciao HPL\n"); return 0; }
Esempio completo: examples/runtime/first_program.hpl, output verificato end-to-end.

## Esempi non validi
Print senza formato letterale -> E0305.
Print con formato sconosciuto -> E0302; numero errato di argomenti -> E0303.
%d con bool oppure %s con valore non string -> E0304.
Escape non riconosciuto -> E0301.

## Confini
Estensione successiva: stringhe e getline in variables/strings_and_input.md.
Conversioni numeriche eseguibili ancora differite.
Un costrutto non supportato viene rifiutato da run prima di qualsiasi effetto del programma.
Output raccolto con limite e scritto al canale, con flush prima dell'input.
Il ritorno implicito di main è 0; un valore da 0 a 255 diventa il codice di uscita (ENTRY-005).
