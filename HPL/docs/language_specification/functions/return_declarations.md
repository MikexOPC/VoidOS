# Dichiarazione del risultato

## Scopo e stato
Registrare l'accordo del 2026-10-14 sulla posizione del risultato.
Firme riconosciute dal parser; forma dei return ordinari verificata da check.

## Regole approvate
- FUNCTION-005: una funzione con risultato dichiara : tipo dopo i parametri.
- FUNCTION-006: la forma è function nome(parametri): tipo seguita dal blocco.
- FUNCTION-007: una funzione senza risultato ha l'indicatore prima del nome.
- FUNCTION-008: return; termina una funzione senza risultato e torna al chiamante.
- FUNCTION-009: raggiungere la fine di una funzione senza risultato torna al chiamante.
- FUNCTION-010: le istruzioni successive a un return eseguito non vengono eseguite.
Forma definitiva per FUNCTION-007: function void nome(parametri) seguita dal blocco.
Void è confermato nella [decisione 013](../../decisions/compiler/013_regole_minime_approvate.md).
La parentesi esplicativa nella sua richiesta non appartiene alla sintassi.

## Funzionamento previsto
Il suffisso dichiara il contratto del risultato senza dedurlo dai return.
L'assenza di risultato è distinta da un risultato numerico zero.
Il punto di ingresso int main mantiene le sue regole dedicate.

## Requisiti di verifica
- Self-hosted: `function void prova() { return 1; }` produce E0209 sul valore.
- Self-hosted: `function prova(): int { return; }` produce E0210 sul punto e virgola.
- Self-hosted: `function prova(): int { return "testo"; }` produce E0215 sul valore.
- `function prova(): bool { return true; }` rispetta il contratto del risultato.
- La copertura corrente del self-hosted è descritta nella decisione 054.
- Parametri interi con suffisso e risultato i64: riconoscimento della firma.
- Funzione senza risultato: riconoscimento dopo la scelta della parola definitiva.
- Ritorno anticipato: nessun effetto dalle istruzioni successive.
- Completamento del corpo senza return: ripresa del chiamante senza valore restituito.
- Return in un blocco interno: uscita dalla funzione, non soltanto dal blocco.
La forma dei return espliciti è verificata: vedere [controlli](return_checks.md).
I percorsi seguono [regole approvate](return_paths.md); verificata compatibilità bool e interi.

## Confini
Una funzione con risultato deve restituire un valore nei percorsi che terminano.
Le nuove regole non definiscono cleanup delle risorse o chiusura globale del programma.
Una funzione priva di entrambi gli indicatori deve essere rifiutata dall'analisi.
Non approva forme alternative come : void o un tipo prima del nome per risultati con valore.
Non definisce l'elenco completo dei tipi restituibili.
I test eseguibili attendono la grammatica e il compilatore.

## Motivazione
- [Decisione 006](../../decisions/functions/006_dichiarazione_del_risultato.md).
- [Decisione 007](../../decisions/functions/007_ritorno_senza_valore.md).
