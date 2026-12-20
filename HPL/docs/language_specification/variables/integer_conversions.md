# Conversioni del nucleo intero

## Scopo
Regole approvate il 2026-10-15, a completamento delle decisioni 008 e 022.

## Funzionamento
CAST-001: int(espressione) produce i32; u8, i16, i32, u32, i64 e u64 (espressione) producono il tipo omonimo.
CAST-002: esattamente un argomento intero; bool, string, void e altri tipi sono rifiutati.
CAST-003: l'argomento è valutato una sola volta; la sorgente mantiene tipo e valore.
CAST-004: ampliare conserva il valore; restringere richiede rappresentabilità nel tipo finale.
CAST-005: valore fuori intervallo a runtime produce E0403, senza saturazione o perdita di bit.
CAST-006: la conversione allo stesso tipo è consentita.
CAST-007: l'argomento conserva il tipo intero inferibile da variabili, operatori e firme.
CAST-008: senza un tipo intero inferibile, i letterali assumono quello della conversione.
CAST-009: check verifica arità, tipi e letterali, senza valutare conversioni o aritmetica.
CAST-010: int e i nomi dei tipi interi non possono essere ridefiniti come funzioni ordinarie.
Non si introducono conversioni implicite tra interi o tra string/bool e numeri.

## Esempi validi dopo l'implementazione
```cpp
int main() {
    int piccolo = 42;
    int grande: i64 = i64(piccolo);
    int copia = int(grande);
    int byte: u8 = u8(copia);
    print("%d %d\n", grande, copia);
}
```
i64(40000) è valido; i16(40000) è valido; u8(256) produce E0217 sul letterale.
`i16(i64(40000))` supera check e produce E0403 quando eseguito; così `u32(-1)` con un valore dinamico.
`i64(numero_i16 + 1)` calcola la somma in i16 prima di convertire.
Esempio con tutti i tipi: examples/runtime/integer_kinds/integer_kinds.hpl.
Esempio completo previsto: examples/runtime/conversions/integer_conversions.hpl.

## Esempi non validi
int() e i64(1, 2) producono E0214 sulla chiamata.
i64(true) e int("42") producono E0215 sull'argomento.
int(print("ciao")) produce E0218 sulla chiamata void usata come argomento.
function i64(): int { return 1; } produce E0219 sulla definizione.
Int è già parola riservata nella forma `int`: `function int` viene rifiutato con E0101.

## Confini
Le conversioni intere non convertono float/double o testo; parse_<tipo> ha una specifica separata.
La conversione non previene overflow durante il calcolo dell'argomento nel suo tipo originale.
Gli errori di esecuzione non sono ancora recuperabili dal programma.
La grammatica esistente copre già le chiamate ai nomi dei tipi interi.
