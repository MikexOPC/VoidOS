# Misure dei componenti UI

## Scopo
Registrare la prima baseline di controllo dei componenti per Stage 0 e self-hosted.

## Funzionamento
Eseguire pwsh -NoProfile -File scripts/ui/measure_components.ps1.
Genera 1, 5 e 20 istanze di un componente con testo e misura tre check per compilatore.
Il report JSON conserva campioni, mediana, data UTC e SHA256 dei compilatori.
I sorgenti sintetici vengono creati in una directory univoca di build e rimossi.

## Confini
La misura include avvio del processo; mancano confronti con una versione precedente.
Compilazione nativa, rendering, picco di memoria e latenza dell'anteprima richiedono misure dedicate.
