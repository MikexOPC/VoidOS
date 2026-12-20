# Struct

## Cosa fanno
Una struct dichiara un tipo con campi nominati e tipizzati. Serve a chi vuole passare insieme più valori.

## Come funzionano
Grammatica proposta, da integrare in grammar.ebnf insieme al parser:
```
struct_declaration = [ "public" ], "struct", identifier, "{", field, { field }, "}" ;
field = binding, ";" ;
field_access = identifier, ".", identifier, { ".", identifier } ;
```
- ST1: i campi seguono la sintassi dei binding: `int x;`, `int piccolo: u8;`, `string nome;`, `buffer dati;`.
- ST2: il nome della struct è un tipo e un costruttore: `Punto p = Punto(1, 2);` con un argomento per campo, nell'ordine.
- ST3: lettura `p.x`; assegnazione `let p.x = 3;`; p deve essere modificabile (non const).
- ST4: un campo struct annidato si legge con `a.b.c`; una struct non può contenere sé stessa, direttamente o no.
- ST5: copiabile se tutti i campi sono bool, interi, string o struct copiabili: assegnare, passare e restituire copia.
- ST6: se contiene un buffer o una struct non copiabile, si sposta come un buffer ([spostamenti](../memory/owned/moves_and_drops.md)).
- ST7: un campo non copiabile non si legge per valore: `buffer b = p.dati;` è rifiutato; si presta con `&p.dati`
  o `&let p.dati` come argomento di chiamata.
- ST8: `&p` e `&let p` prestano l'intera struct (parametri `&Punto p`); `&` e `&let` valgono anche per le struct copiabili.
- ST9: `==` e le altre operazioni tra struct non esistono; una struct non è globale se non è copiabile.
- ST10: layout in memoria e dimensione non sono specificati.

## Errori (fase 3, implementati)
- E1101: struct che contiene sé stessa. E1102: campo dichiarato due volte o nome della struct già usato (anche da funzione o tipo).
- E1103: campo inesistente nella struct o accesso a un campo su un tipo non struct. E1104: spostamento da un campo non copiabile (ST7).
- E1105: tipo sconosciuto in variabili, parametri, risultati e campi. E1106: struct non copiabile come variabile globale (ST9).
- Riusati: E0214 (argomenti), E0215 (tipi), E0204 (nome sconosciuto), E0206 (const o scrittura via &Punto), E1002, E1004, E1008.
- Dettagli: [errori di riferimenti e struct](../../diagnostics/reference_errors.md). Lettura di p.x attraverso un parametro &Punto è ammessa; E1001 vale anche per le struct non copiabili spostate.

## Esempi non validi (non ancora eseguibili)
```hpl
struct Punto { int x; int y; }
int main() { Punto p = Punto(1); }              // numero di argomenti
int main() { Punto p = Punto(1, 2); int z = p.z; }  // E1103
```

## Cosa non fanno
Niente valori predefiniti dei campi, nessun accesso a campi privati, nessun confronto, nessuna conversione tra struct.
