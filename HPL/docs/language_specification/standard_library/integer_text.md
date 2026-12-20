# Lettura di interi da testo

## Scopo
Regole approvate il 2026-10-15, decisione 026; permettere calcoli sull'input di getline.

## Funzionamento
TEXTINT-001: parse_int(testo) produce i32; parse_u8, parse_i16, parse_i32, parse_u32, parse_i64 e parse_u64 producono il tipo omonimo.
TEXTINT-002: esattamente un argomento string, valutato una sola volta senza modificarlo.
TEXTINT-003: segno ASCII + o - facoltativo, poi almeno una cifra ASCII 0..9, base dieci.
TEXTINT-004: zeri iniziali consentiti; -0, +0 e 0 rappresentano zero.
TEXTINT-005: tutta la stringa deve corrispondere, senza spazi, separatori, prefissi o decimali.
TEXTINT-006: formato invalido produce E0601, intero valido fuori intervallo produce E0602.
TEXTINT-007: controllo completo del formato prima dell'intervallo, anche per testo molto lungo.
TEXTINT-008: check verifica arità e tipi, senza eseguire il parsing di testo letterale o dinamico.
TEXTINT-009: ridefinire parse_int o parse_<tipo> come funzioni produce E0220.
TEXTINT-010: gli errori runtime interrompono il programma e preservano l'output già scritto.
Le quote di input/testo e azioni già esistenti restano attive.
Le conversioni intere accettano solo interi, secondo la decisione 025.

## Esempio da verificare nell'implementazione
```cpp
int main() {
    print("Quanti anni hai? ");
    int anni = parse_int(getline());
    print("Tra un anno avrai %d anni.\n", anni + 1);
}
```
Con input 20, il calcolo produce 21; con input 2147483647 il parsing riesce ma anni + 1 produce E0403.
Esempio previsto in examples/runtime/numeric_input/age_program.hpl.

## Esempi non validi
`parse_int("")` produce E0601 quando eseguito.
parse_int("20 anni"), parse_int(" 20") e parse_int("1.5") producono E0601 a runtime.
parse_int("3000000000") e parse_u8("256") producono E0602 a runtime, non durante check; parse_u8("-1") produce E0602.
parse_i64("999999999999999999999x") produce E0601, non E0602.
parse_int(20) produce E0215 sull'argomento; parse_int() produce E0214 sulla chiamata.

## Confini
Nessuna conversione implicita, accettazione di cifre Unicode o rimozione automatica di spazi.
Nessuna API recuperabile, base diversa da dieci, trim, float o double.
La grammatica HPL resta invariata: queste API usano identificatori e chiamate già supportati.
