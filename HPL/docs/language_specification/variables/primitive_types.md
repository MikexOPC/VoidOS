# Compatibilità del nucleo dei tipi

## Scopo e stato
Regole approvate il 2026-10-15; estese il 2026-10-16 ai tipi u8, i16, i32, u32, i64, u64 e il 2026-12-17 (decisione 047) a i8, u16, float, double e char. Int equivale a i32.

## Funzionamento
TYPE-001: dichiarazioni, let, argomenti e return devono rispettare il tipo dichiarato.
TYPE-002: niente conversioni implicite tra tipi interi diversi, né tra bool e interi.
TYPE-003: letterali interi assumono il tipo intero atteso; senza contesto sono i32.
TYPE-004: un letterale fuori intervallo produce E0217, senza saturazione o troncamento.
TYPE-005: il minimo di ogni tipo con segno è rappresentabile; un letterale negativo per un tipo senza segno è E0217.
TYPE-011: la negazione di un valore senza segno è E0216; u8, u32 e u64 non hanno minimo negativo.
TYPE-006: +, -, *, / accettano interi o float dello stesso tipo; ++ richiede interi; nessuna conversione implicita tra float e double o tra interi e float.
TYPE-007: == e != accettano bool, string, char, interi o float dello stesso tipo.
TYPE-008: <, >, <=, >= richiedono interi, float o char dello stesso tipo.
TYPE-012: letterali decimali assumono float o double dal contesto; senza contesto sono double. Divisione float per 0.0 segue IEEE-754 (inf/NaN).
TYPE-013: char rappresenta un singolo valore scalare Unicode (32 bit, UTF-8 in print con %c); conversione esplicita u32(c); nessuna aritmetica.
TYPE-009: una funzione void può essere chiamata come istruzione, non usata come valore.
TYPE-010: tipi di parametri e risultati sono noti anche prima della definizione della funzione.
Il contesto viene dalla destinazione, dal parametro o dal risultato dichiarato.
Negli operatori interi prevale il contesto esterno; in sua assenza l'operando intero tipato, poi i32.
I confronti non trasmettono il proprio risultato bool agli operandi interi.
Nomi e firme non risolti, errori e tipi non completati non generano errori a cascata.

## Esempi validi
int numero: i64 = 40000;
function numero(): i64 { return 40000; }
function pronto(bool stato): bool { return stato; }
Esempio verificato: examples/semantic_analysis/typing/primitive_types.hpl.

## Esempi non validi
int numero = 3000000000; -> E0217 (fuori da i32).
int piccolo: u8 = 256; e int meno: u8 = -1; -> E0217.
int numero = true; -> E0215.
function numero(): bool { return 1; } -> E0215.
Due tipi interi diversi nello stesso operatore senza conversione esplicita -> E0216.
Uso di una chiamata void come valore -> E0218.
Fixture CLI: tests/end_to_end/fixtures/typing/invalid_types.hpl.

## Confini
Tipi i128, u128, isize, usize restano futuri.
Print supporta %d (interi), %f (float/double, 6 decimali), %c (char UTF-8), %s (string) e %%.
Conversioni float(x)/double(x) e float->intero (con errore/trap su NaN, inf o fuori intervallo) sono verificate su run-ir, CFG e backend nativo LLVM.
Il compilatore verifica l'intervallo dei letterali, non tutti i risultati aritmetici.
