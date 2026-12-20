# Libreria standard nel linguaggio

## Scopo
Specificare API predefinite e controlli statici/runtime, incluso l'argomento modificabile di getline.

## Funzionamento
Le API sono normali chiamate con firma nota al primo esecutore, disponibili senza import.
Implementazione, risorse e collegamento ai canali sono descritti in docs/standard_library/.

## Confini
Non definisce moduli, pacchetti o import futuri; non autorizza accessi impliciti a risorse.

## API
- [Testo decimale verso interi](integer_text.md).
- Print segue ../formatted_output.md; getline segue ../variables/strings_and_input.md.
- [Input in una variabile: regole approvate](typed_input_proposal.md).
