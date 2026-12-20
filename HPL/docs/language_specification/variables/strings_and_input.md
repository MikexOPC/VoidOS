# Stringhe e lettura di righe

## Scopo
Regole approvate il 2026-10-15: testo UTF-8 e primo input interattivo.

## Regole
STRING-001: string è un tipo distinto, senza conversioni implicite con numeri o bool.
STRING-002: dichiarazioni inizializzate, let, const, scope, parametri e risultati seguono le basi.
STRING-003: assegnazione e passaggio sono per valore; riassegnare una copia non cambia l'originale.
STRING-004: == e != confrontano i byte UTF-8; nessuna normalizzazione Unicode implicita.
STRING-005: aritmetica, incremento, ordinamento, condizioni e operatori logici rifiutano string.
STRING-006: %s accetta espressioni string; il formato di print resta letterale.
INPUT-001: la forma getline() non ha argomenti, restituisce string e legge dallo standard input.
INPUT-002: LF e CRLF finali vengono rimossi; altri caratteri, incluso CR isolato, restano.
INPUT-003: riga vuota valida; ultima riga senza terminatore valida se contiene byte.
INPUT-004: EOF senza byte, codifica invalida, errore di lettura e riga eccessiva sono errori distinti.
INPUT-005: il prompt già prodotto viene scritto prima di attendere input.
INPUT-006: check non legge input e non esegue chiamate.
INPUT-007: default 16 KiB di riga con terminatore, 1 MiB di testo vivo, configurabili in Rust.
Le copie possono condividere byte immutabili: ogni allocazione viva conta una volta nella quota.
Lettura e attesa dell'utente sono bloccanti, senza scadenza temporale automatica.
Un nuovo valore deve rientrare nella quota prima di sostituire il precedente.
Print e getline sono API predefinite: ridefinirle non è supportato dal primo esecutore.

## Esempio valido dopo l'implementazione
```cpp
function identita(string testo): string { return testo; }
int main() {
    print("Nome? ");
    string nome = getline();
    print("Ciao, %s!\n", identita(nome));
}
```

## Esempi non validi
`string nome = 10;` produce E0215, tipo incompatibile.
`getline(10);` produce E0221, destinazione modificabile richiesta dalla decisione 029.
`string nome = "a" + "b";` produce E0216, operatori incompatibili.
`if ("ciao") {}` produce E0207, condizione non bool.
Gli esempi di istruzioni non valide si intendono all'interno di main.

## Confini
Nessuna concatenazione, indicizzazione o stringa mutabile.
Per il testo numerico: ../standard_library/integer_text.md, senza conversioni implicite.
Nessuna API per recuperare da EOF: serve una decisione successiva per leggere fino alla fine.
La decisione 029 aggiunge getline(&let nome): ../standard_library/typed_input_proposal.md.
Le quote misurano risorse logiche, non tutta la memoria del processo o dell'allocatore.
Ricerca: docs/decisions/runtime/024_stringhe_e_input_proposta.md.
