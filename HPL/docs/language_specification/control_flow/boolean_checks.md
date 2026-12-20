# Controllo statico delle condizioni

## Scopo
Applicare CONTROL-003: if, else if, while e for richiedono condizioni bool.
Applicare la regola bool degli operatori && e || approvati.

## Funzionamento
Letterali booleani e variabili dichiarate bool sono riconosciuti come bool.
I confronti producono bool; compatibilità degli operandi bool e interi verificata secondo la decisione 022.
Letterali numerici e stringhe sono non bool; tutti i tipi interi, float e double sono non bool.
Il controllo segue lo scope del binding, compresi parametri e shadowing.
Ogni operando logico noto non bool produce E0208 sull'intervallo dell'operando.
Una condizione nota non bool produce E0207 sull'intervallo della condizione.
Gli errori logici e i nomi non definiti non generano un secondo errore sulla condizione.

## Esempi di conformità
Valido: int main() { bool pronto = true; if (pronto || false) {} }
Non valido: int main() { if (1) {} } -> E0207.
Non valido: int main() { if (true || 1) {} } -> E0208.
Fixture valida in examples/semantic_analysis/boolean_conditions.hpl.
Fixture non valida in tests/end_to_end/fixtures/invalid_condition.hpl.

## Confini
Chiamate ordinarie bool e interi risolte; tipi non completati e chiamate speciali restano non verificabili.
Non definisce nuovi tipi, conversioni fra interi, overflow o rappresentazione delle stringhe.
Assegnazioni, aritmetica e firme sono verificate nel nucleo bool e interi, non negli altri tipi.
Non esegue il programma né verifica il cortocircuito del runtime.
