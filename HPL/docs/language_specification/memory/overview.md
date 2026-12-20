# Base del modello di memoria

## Scopo
Conservare le regole gia funzionanti e preparare l'ownership delle future risorse.

## Funzionamento
La [base approvata](ownership_foundation.md) distingue scalari, testo e risorse future.
I termini sono nel [glossario](glossary.md).
Ricerca e sequenza: [037](../../decisions/memory/037_base_memoria_e_compatibilita.md).
Preparazione tecnica: [piano CFG](../../intermediate_representation/control_flow/overview.md).
Prima fase di tipi posseduti e riferimenti (proposta): [specifica](owned/overview.md), decisione 042.
Struct e array (proposta): [specifica](../composite_types/overview.md), decisione 044.

## Confini
Non aggiunge riferimenti generali, puntatori, array o nuove parole chiave.
Le regole future di move, prestito e rilascio richiedono specifica e accordo prima del codice.
