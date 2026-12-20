# 039: verifica delle fonti delle decisioni 034 e 035

## Stato e contesto
2026-10-16: integrazione documentale; nessuna modifica alle regole adottate.
034 e 035 conservano le ricerche originarie non verificate e rinviano a questa precisazione.
Problema: distinguere scelte HPL, fatti verificati e affermazioni ancora non verificate.

## Interi: confronto verificato
- Rust: tipi con/senza segno a larghezza fissa; isize/usize dipendono dal target.
  Un letterale intero senza suffisso puo essere inferito; se il tipo non e determinato usa i32.
  Le larghezze esplicite rendono controllabile l'intervallo, ma richiedono conversioni fra tipi.
- Go: int e uint hanno dimensione dipendente dall'implementazione, 32 o 64 bit;
  i tipi numerici nominati restano distinti anche quando hanno la stessa dimensione.
  E una scelta diversa dal default i32 fisso di HPL, non una regola da copiare implicitamente.
- Zig 0.15.2: tipi interi anche a larghezza arbitraria entro il limite documentato;
  Debug e ReleaseSafe mantengono i controlli, ReleaseFast/ReleaseSmall li disabilitano.
  Descrivere quei controlli come presenti solo in debug e incompleto.
Nessun rimpianto viene attribuito agli autori; si confrontano flessibilita e costi del modello.
HPL conserva i sei IntegerKind e overflow rilevato secondo il proprio contratto.

## Codici di uscita: confronto verificato
- Rust ExitCode espone From<u8>, ma avverte che i significati numerici non sono portabili.
- Go os.Exit(int) termina senza eseguire defer e consiglia 0-125 per portabilita.
- Windows ExitProcess riceve UINT; l'API non determina il contratto del main di HPL.
HPL mantiene 0-255 come scelta gia adottata, senza promettere identici significati su ogni OS.
Non si attribuisce a un return HPL il comportamento di os.Exit sui cleanup.
I link Open Group per POSIX e il draft C n1570 non sono stati accessibili tramite browser:
le corrispondenti affermazioni delle note originarie restano non verificate in questo intervento.

## Misure e confini
Il CSV della 035 contiene una variazione massima delle mediane di +8,5%, non +8%.
Fonte locale: benchmarks/results/integer_kinds/2026_10_16_engines.csv; misure non ripetute qui.
Questa correzione non dimostra prestazioni su altre macchine o su un futuro backend nativo.
La direzione di memoria della 036 e precisata separatamente dalla 037.
Non aggiunge dipendenze, API, costi runtime, parole riservate o aggiornamenti al compilatore.

## Fonti consultate il 2026-10-16
- https://doc.rust-lang.org/reference/types/numeric.html
- https://doc.rust-lang.org/reference/expressions/literal-expr.html#integer-literal-expressions
- https://go.dev/ref/spec#Numeric_types
- https://ziglang.org/documentation/0.15.2/#Integers
- https://ziglang.org/documentation/0.15.2/#Build-Mode
- https://doc.rust-lang.org/std/process/struct.ExitCode.html
- https://pkg.go.dev/os#Exit
- https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-exitprocess
