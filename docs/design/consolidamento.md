# Design del consolidamento

## Piano di stabilizzazione del 13 dicembre 2026

1. **Fatta.** Shell senza desktop. Il runner distingue i due esiti.
2. **Fatta.** Il Manager conserva gli errori riportati dalle callback di
   arresto, anche durante il rollback. Le API native che restituiscono
   `void` non comunicano eventuali errori interni al Manager.
3. **Fatta per gli errori I/O simulati.** Flush di tutti i volumi, primo
   errore propagato, lettura dopo rimontaggio FAT32. Rimane da provare
   la perdita di alimentazione su un disco di prova.
4. **Parziale.** 4.1 fatta: regia estratta dal driver PS/2 nel backend
   x86, percorso USB-only corretto, 10 boot ordinari, fallback senza
   GUI e stress 30+30 minuti superati. 4.2 fatta, coordinamento comune
   e backend x86 verificati. 4.3 fatta, ciclo di vita
   nel Manager. 4.4 e 4.4.1 fatte: autoregistrazione COFF e validazione
   SMP stabilizzata nel runner. 4.5 fatta: grafo DAG con dipendenze
   `REQUIRED`/`OPTIONAL`/`ANY_OF`, allocazione dinamica a pagine RO
   autorizzate sull'heap kernel. 4.6 fatta: avvio degradato, stati
   `DEGRADED`/`RECOVERING`, recovery finito con cleanup/cooldown e
   chiusura `SAFE` sui provider `ANY_OF`. 4.7 parziale: avvio parallelo
   controllato per ondate del DAG su BSP + AP (fino a 4 worker),
   protezione SMP di finestra pagina, registry IRQ BSP, IOMMU e log
   per riga, correzione `CR0.CD/NW` sul trampoline AP. D-014 blocca la 4.8.
5. **Non fatta.** Integrity e Bridge. Distinguere un servizio indisponibile
   da uno che non risponde e verificare il recupero con IPC reale.
6. **Non fatta.** Separare le syscall per famiglia e dividere i sorgenti
   sopra 1000 righe per responsabilita, verificando ABI e permessi.
7. **Non fatta.** Rimuovere gli include x86 dal codice comune, partendo
   dal contratto di boot.
8. **Non fatta.** Misurare latenza, memoria e throughput con 1, 2, 4 e 8
   vCPU a carico ripetibile, riportando mediana e p95.
9. **Non fatta.** CI, dieci boot consecutivi sulla stessa immagine,
   stress di almeno 30 minuti e prova separata su PC fisico.

### Percorso approvato per la task 4

Partire da A, passare al coordinamento comune B, poi estendere Manager
e distribuire le registrazioni per arrivare all'architettura ibrida E.
Nessuna esecuzione parallela finche il percorso sequenziale non e solido.

### Task 4.2 - coordinamento comune

Il dispatcher avvia i servizi, poi lo userspace e la sessione input.
Il backend x86 possiede i descrittori e il contesto delle callback.
Il Manager copia i nodi durante la registrazione. Il contesto prende
in prestito ambiente, clock e directory fino al termine della sessione.
Il contratto in `kernel/startup/services.h` lega il backend al kernel
in fase di link. Il boot iniziale usa ancora `kernel/startup/startup.h`.

Il codice comune passa al Manager nodi, canary, clock e funzione
di protezione. Integrity controlla heap, VFS e rete insieme
ai controlli SMP e Bridge del backend. Il polling serve Bridge e USB
prima della rete e di Integrity. Lo scheduler prepara lo stop input,
sincronizza il VFS, drena gli IRQ, arresta il Manager e libera i task.
Un errore di sync resta visibile anche se lo shutdown riesce.

### Task 4.3 - ciclo di vita dei servizi

Il BSP chiama `lifecycle_boot` una volta. Il Manager registra i nodi,
costruisce il piano, protegge la pagina e avvia i servizi in ordine.
Se la protezione fallisce, il piano resta bloccato e inutilizzabile.
Durante avvio e arresto le callback non possono aprire una seconda
transizione. Ripetere lo start a regime o lo stop a chiusura conclusa
non ripete le callback. Dopo lo stop non si riavvia il piano.

Se un nodo essenziale fallisce o il suo padre non parte, il Manager
arresta i nodi avviati in ordine inverso. Un errore di stop prevale
sull'errore iniziale e resta consultabile. La fase ha un solo scrittore.
La protezione dalle chiamate annidate non sincronizza CPU concorrenti.
Il limite di 32 nodi resta legato alla pagina protetta del piano.

### Task 4.4 - registrazione dai sottosistemi

Ogni servizio dichiara con `X86_SERVICE` un descrittore costante e
un puntatore in `.rdata$vos$m`. Il linker COFF ordina i puntatori fra
due estremi in `.rdata$vos$a` e `.rdata$vos$z`. La conversione in ELF
li lascia nel segmento di sola lettura. Il formato resta interno a x86.

Storage riunisce i dispositivi che forniscono cache al VFS, compreso
xHCI. La rete conserva il fallback da VirtIO a E1000. IOMMU e audit
dichiarano i loro servizi nei moduli di avvio. Il backend conserva gli
ID richiesti dalla produzione. La presenza del descrittore e distinta
dalla disponibilita del dispositivo o dalla selezione del profilo.

Il Manager raccoglie i descrittori per ID, rifiuta duplicati e voci
mancanti, assegna il contesto comune dove manca quello del servizio.
Il planner decide l'ordine con i pesi e le dipendenze esistenti.
La copia temporanea sullo stack del BSP vive fino a `lifecycle_boot`.
Il Manager copia i dati prima di avviare le callback.

### Task 4.5 - dipendenze multiple e allocazione dinamica

Il planner Rust (`planner.rs`, `no_std` panic-free, zero heap interno)
costruisce un DAG su scratch buffer fornito dal chiamante con archi
tipizzati `REQUIRED`, `OPTIONAL` e `ANY_OF` (retrocompatibile con
`ParentId`). Rileva cicli sul grafo completo, rifiuta auto-dipendenze,
duplicati e target assenti, filtra per profilo (`ORDINARY`/`FAST`/`SAFE`)
e `max_weight`, ed esegue ordinamento topologico deterministico (Kahn)
rispettando le dipendenze prima di pesi e sottopesi.

Il Manager alloca dinamicamente staging, scratch, stato runtime e pagine
immutabili della policy tramite `startup_arch_alloc_pages` sull'heap
kernel (tetto anti-overflow 1024 nodi / 4096 archi, nessun limite fisso
a 32 nodi). `startup_arch_protect_ro` marca RO (`PTE.R/W=0`, `invlpg`)
le pagine della policy e le registra con `x86_heap_authorize_ro` affinché
l'inventario paging verifichi `P=1, R/W=0, NX=1` sulle sole pagine
autorizzate. `vfs` dichiara `ANY_OF(virtio_blk, ahci, nvme, xhci)`;
`security` dichiara `REQUIRED(vfs)` + `OPTIONAL(net)`.

### Task 4.6 - avvio degradato e recovery

`StartFn` supporta tre esiti retrocompatibili (`LIFECYCLE_STEP_FAILED=0`,
`OK=1`, `DEGRADED=2`) mappati su `STARTED`, `DEGRADED` e `FAILED`. Solo
`STARTED` soddisfa dipendenze `REQUIRED`/`ANY_OF`; in shutdown e rollback
vengono fermati sia i nodi `STARTED` sia quelli `DEGRADED`. I controller
storage (`virtio_blk`, `ahci`, `nvme`, `xhci`) non sono essenziali
singolarmente, mentre `vfs` resta `ESSENTIAL`: in `SAFE` il planner
mantiene attivi i provider `REQUIRED`/`ANY_OF` dei nodi `ESSENTIAL`
escludendo `net` (`OPTIONAL`). Il recovery (`LIFECYCLE_FLAG_RECOVERABLE`,
`MaxRetries <= 3`, `RetryCooldownMs`) esegue sempre `StopFn` prima di
riprovare `StartFn`, si arresta se il cleanup fallisce e traccia lo stato
solo in memoria RW (`g_rt.Nodes`) senza alterare le pagine RO della
policy. `Integrity` registra un check `lifecycle` che segnala `DEGRADED`
su `FailedNodes > 0`.

### Task 4.7 - avvio parallelo controllato

Il Manager esegue il piano DAG per ondate (`lifecycle_run_startup_parallel`
in `manager/lifecycle/lifecycle.c`): a ogni iterazione seleziona i nodi
pronti (dipendenze soddisfatte) con flag `LIFECYCLE_FLAG_PARALLEL` e senza
`LIFECYCLE_FLAG_BSP_ONLY` e li invia in batch all'esecutore architetturale
(`LIFECYCLE_PARALLEL_EXEC`), mantenendo il percorso sequenziale su 1 CPU o
quando `Parallel == NULL`. Se un nodo essenziale fallisce nel batch, il
Manager attende la barriera dell'ondata prima del rollback inverso.

Sul backend x86 (`arch/x86/kernel/startup/batch.inl`, incluso da
`services.c` e dal test host), `startup_arch_parallel_batch`
pubblica fino a 3 slot AP (`g_ap_boot_slots[]`) e sveglia gli AP tramite
`xis_publish` + `xis_native_send`. Gli AP eseguono il lavoro da
`xad_native_poll` tramite `x86_startup_ap_poll`. Il BSP esegue il primo
elemento del gruppo, poi avvia il timeout di 10 s della barriera.
Il timeout usa il PM timer del contesto di attesa BSP, disponibile prima
della GUI. Il cronometro accumula i delta anche quando il contatore torna
a zero. Lettura fallita, intervallo ambiguo o contatore fermo per MaxPolls
campioni consecutivi fanno fallire l'attesa.

Durante `kernel_startup_services` il backend x86 riserva l'ultimo AP
pubblicato al controllo del BSP. Resta disponibile al massimo il minimo
tra quattro worker e il numero di CPU meno uno, BSP compreso. Con due CPU
il BSP esegue il piano sequenziale mentre l'AP lo sorveglia. Con una
sola CPU o senza runtime AP pubblicato manca il controllo indipendente.

Il BSP attende la conferma di avvio prima di chiamare il Manager e la
conferma di arresto prima di restituire l'AP allo scheduler. Entrambe
le attese hanno un limite di 10 s. Il supervisore accumula i tick PM
e pubblica i millisecondi trascorsi per tutti i worker. Il clock
risulta relativo alla fase di startup. Il percorso a CPU singola
senza TSC puo ancora riportare durate nulle.

Ogni lettura del clock di startup dal BSP avanza la generazione del
controllo. Le letture degli AP non la modificano. La soglia di 30 s
senza avanzamento comprende un intervallo per il lavoro locale, uno
per la barriera e uno per il recupero. Alla scadenza il supervisore
confronta atomicamente la generazione prima di dichiarare
`LIFECYCLE_BSP_STALLED`. Un progresso o arresto concorrente invalida
la scadenza. La perdita del clock arresta il boot. Non si tenta di
smontare un driver mentre la sua callback e ancora in esecuzione.
Il controllo termina prima dello userspace e richiede un AP operativo.

Il BSP pubblica Item prima dello store release PENDING. Dopo il load acquire
solo l'AP che vince il confronto atomico PENDING -> RUNNING legge Item.
Il BSP puo ritirare PENDING con un confronto atomico concorrente. Dopo
RUNNING, solo l'AP azzera Item e pubblica DONE con release dopo l'ultima
scrittura. Il BSP acquisisce DONE prima del riuso. Ogni cancellazione
interrompe l'intero batch e nessuno slot cancellato viene ripubblicato.

Su invio parziale il BSP passa direttamente al recupero. Su scadenza della
barriera concede un secondo intervallo di 10 s condiviso dai lavori residui.
Se un AP resta in esecuzione, LIFECYCLE_AP_DRAIN_FAILED arresta il boot
senza rilasciare il workspace o fermare driver sotto un altro processore.
RunBatch puo restituire zero solo dopo la fine di tutti gli accessi.
Il Manager conserva OK e DEGRADED per lo stop inverso, distingue FAILED
da NOT_RUN e non esegue retry durante il rollback. Un elemento NOT_RUN
in un batch dichiarato riuscito comporta lo stesso rollback.

Il BSP inizializza il lock del registro IRQ prima della pubblicazione del
registro. Bind e unbind SMP richiedono un contesto valido e il lock acquisito.

Per rendere sicuro l'avvio concorrente dei driver PCI (`virtio_blk`, `ahci`,
`nvme`, `xhci`, `net`), sono stati protetti con lock a rank strettamente
crescente: `iommu_lock` (rank 180), `irq_bsp_lock` / `x86_irq_registry_bsp_*`
(rank 240) e `window_lock` su `X86_KERNEL_PAGE_WINDOW` / `x86_apic_borrow`
(rank 250), oltre alla serializzazione per riga di `kernel_log()`. Nel
trampoline AP (`entry.asm`) sono stati azzerati `CR0.CD` (bit 30) e `CR0.NW`
(bit 29) insieme a `EM`/`TS` (Intel SDM Vol. 3A §§9.1.1, 11.5.1), rimuovendo
lo stato di cache disabilitata ereditato dal reset SIPI.

### Alternative iniziali

- **A, integrazione x86.** Il dispatcher avvia i servizi prima di aprire
  la sessione input. Spostare registrazione, callback e controlli di
  integrita in `arch/x86/kernel`. Conservare ordine e dipendenze attuali.
- **B, coordinamento comune.** Il livello `kernel/startup` possiede le fasi.
  Un adattatore x86 espone callback e contesto opaco. Richiede un contratto
  comune per clock, dispositivi e diagnostica.

In entrambi i casi verificare i passaggi da registrazione a sigillo,
avvio, esecuzione e arresto. Un errore essenziale interrompe l'avvio e
attiva il rollback. Il flush precede la chiusura dei driver. Il log deve
distinguere gli errori dei servizi da quelli di input. Verificare su
`ordinary` con e senza PS/2, con GUI assente e con una callback fallita.
La modifica non introduce avvio parallelo delle callback.

Riferimento per l'ordinamento dei servizi e la separazione dai driver
nel [manuale di architettura FreeBSD](https://docs.freebsd.org/en/books/arch-handbook/sysinit/).

## Piano storico

Versione completa precedente in `docs/design/k1-higher-half.md`, `docs/design/g7-smp-user.md`, `docs/design/project-direction.md` e `docs/design/k6-design.md` (Migrazione della build), al commit `efecb8b`.

L'immagine Meson `ordinary` riunisce shell e programmi incorporati in
ring 3 e mantiene il dispatcher BSP dopo `exit` e senza PS/2.
Il consolidamento richiede ancora preemption su tutte le CPU e una
build avviabile con un solo comando.

## Layout e risorse

`arch/x86/configs/layout.h` definisce gli intervalli condivisi fra
loader, kernel e strumenti. L'immagine del kernel è nello slot 511 da
`0xFFFF_FFFF_8000_0000`, il ricorsivo nello slot 510. Mappa e contratto
di boot usano 479–480, dispositivi, heap e AP usano 481–487. Lo slot 488
contiene stack, finestra di pagina, arena e LAPIC. Il kernel rimuove lo
slot basso della capsula dopo aver installato e verificato stack,
descrittori e root. Le pagine del loader restano riservate.

Le lease hanno un proprietario esplicito. Una risorsa con mapping
attivo o rilascio incerto resta pinned. Dopo l'avvio degli AP, il
riuso dei frame dopo un unmapping aspetta gli ACK del flush TLB.
Il percorso di errore trattiene la risorsa se un ACK manca.
[Contratto di revoca](../../arch/x86/mm/paging/retirement/documentation/design.md).

## Lock, CPU e scheduler

Il ticket lock con salvataggio di IF usa stato per CPU, rango e rilascio
LIFO. Le sezioni critiche sui metadati di memoria evitano hardware e
callback. GS identifica il contesto per CPU. Per gli AP il BSP prepara
risorse private, verifica e sigilla il gruppo prima di INIT/SIPI e
conserva le lease dopo il punto irreversibile. Gli AP ammessi rispondono
a PING e shootdown. Il panic coordinato usa NMI e attese limitate.
[Design per CPU](../../arch/x86/kernel/cpu/percpu/documentation/design.md).

BSP e AP condividono IDT, ingresso Assembly e dispatch IRQ. GS seleziona
il registro di sottoscrizioni e i token della CPU corrente. Gli AP
possiedono il proprio IPI di servizio. I dispositivi restano sul BSP.

La scelta K4-C usa una coda globale con lock, stato e affinità in Rust,
dispatcher per CPU e switch all'uscita dell'IRQ in Assembly. In
`ordinary` il timer LAPIC D1h sospende i task BSP e AP
anche fuori dalla finestra di attesa. I task partono con IF=1 e il
quanto nominale è 10 ms. Il runner verifica i contatori di preemption
nelle sessioni shell e soak. I driver e gli IRQ dei dispositivi restano
sul BSP. Il comando `ap <n> [cpu]` inoltra un job fidato all'AP scelto,
con AP1 come valore predefinito, e ne raccoglie lo stack dopo la quiescenza.

Il dispatcher BSP di B2 continua dopo `exit` e senza controller PS/2.
La sessione rilascia task, stack, IRQ e binding. Il runtime mantiene
timer LAPIC, watchdog HPET e servizio bridge. L'attesa usa il percorso
HPET con interrupt attivi. B2-3 chiude le prove di questo ciclo di vita.
La preemption AP della task 4 è fatta. La selezione senza affinità
fissa resta la task 5.
Il runtime permanente AP è fatto. Ogni AP mantiene admission e
autorità fra i job e dopo la chiusura PS/2. Il BSP raccoglie lo stack del
job soltanto dopo la conferma di ritorno nel dispatcher AP. L'attesa AP
usa `STI; HLT`, con selezione della coda protetta prima di aprire IF.
Ogni AP calibra e possiede il proprio timer D1h. La sessione PS/2
mantiene ownership e raccolta dei job, mentre i timer restano al runtime.
[Design dello scheduler](scheduler-produzione.md) ·
[Validazione BSP/AP](../validation/consolidamento.md#cpu-e-scheduler).

## Oggetti driver

L'oggetto ha un owner esplicito e dichiara il proprio contesto di
esecuzione. Lease, mappature e vettori appartengono all'oggetto e si
rilasciano dopo aver fermato la sorgente. Clock, allocatore e altre
dipendenze arrivano come parametri. La sincronizzazione dipende dai
contesti che accedono allo stato, compresi IRQ e altre CPU. G6 applica
queste regole alla presentazione, alla sessione VT-d e alla console.

## Build e migrazione

Meson costruisce il grafo Ninja dal piano risolto dallo strumento Rust
in `scripts/tooling/build-plan/`. `kernel-build` esegue i passi, genera
le dipendenze, controlla le copie del layout, collega il PE e lo converte
in ELF. C e Assembly usano MSVC/MASM, il trampolino usa NASM e il
programma incorporato usa il target Rust `x86_64-unknown-none`.
I depfile derivano da `/sourceDependencies` per C e da `--emit=dep-info`
per Rust. Gli include MASM sono rifiutati perché il tool non ne produce
le dipendenze. Il link usa `/Brepro`.

Il runner Rust gestisce la VM posseduta, le scadenze del monitor, i log
e il confronto fra esecuzioni. La migrazione delle suite host procede
per gruppi verificando conteggi, esiti e casi negativi. Il bootloader
resta sullo script PowerShell. I profili diagnostici disponibili solo
in `build.ps1` vengono ritirati quando la prova equivalente gira
altrove. Restano il percorso di build a un comando e la migrazione delle suite host.
Il workflow CI esegue suite host e un boot QEMU. [Istruzioni di build](../../README.md).

Il debito aperto comprende i limiti fissi di task, IRQ e heap, i driver
sul BSP, la duplicazione delle attese con deadline e della geometria nei
runner, e i percorsi diagnostici nel kernel. Il registro mantiene le
voci su console, VT-d e strumenti. [Debito tecnico](../future-work.md).

## Backend x86

I documenti completi precedenti sono nelle cartelle dei moduli x86 al
commit `8bad38a`.

### Staging ELF del loader

Il profilo identity del loader ammette staging allineato a 4 KiB,
con base almeno 4096 e fine esclusiva entro 2^47. Il validatore
controlla numero di pagine, moltiplicazione e somma prima che il
loader azzeri o copi. Le allocazioni distinte sono registrate per
consentire il rollback anche se il controllo fallisce. Un rilascio
fallito resta ritentabile. Un alias ambiguo viene rifiutato e
trattenuto. Riferimenti UEFI 2.10 §7.2.1 e Intel SDM Vol. 3A §4.5.

### Contesti per CPU, avvio AP e IPI

Il registro di boot distingue indice logico, ID APIC e UID ACPI e
ammette al massimo 64 CPU. GS identifica il contesto dei lock della
CPU. Le attese usano il clock ACPI PM con un limite di iterazioni.
Ogni AP ha stack, IST, GDT/TSS e contesto privati. Il BSP prepara
la riserva bassa, la root inattiva, il trampolino e i record prima
di sigillare il gruppo. Il codice e la pagina dati d'ingresso sono
distinti. Dopo il punto irreversibile, un guasto trattiene le lease.
L'ammissione lega identità e generazione al contesto privato. Il BSP
riarma la pagina dati soltanto dopo la conferma di parcheggio.

Nel boot ordinario xAPIC gli AP parcheggiati servono PING e flush TLB.
Il BSP modifica le mappature e aspetta gli ACK della generazione
corrente, pubblicati dopo EOI, prima del riuso. Ogni CPU ricarica CR3
con PGE e PCIDE disabilitati. L'handler non alloca e non prende lock.
Il panic coordinato elegge un reporter e usa NMI, record privati e
attese limitate. I rendezvous di prova e i guasti iniettati sono nei
profili separati. Per il flush, Intel SDM Vol. 3A §§4.10.4–4.10.5.

### Scheduler, LAPIC e paging

Gli stack delle task hanno guardie e lease. Il backend torna al
dispatcher prima del rilascio e attende lo shootdown se gli AP
sono attivi. L'ordinaria usa lo switch diretto. Il probe di
preservazione appartiene al profilo dedicato.

La calibrazione LAPIC delimita i campioni con il clock ACPI PM,
richiede due stime compatibili e limita i tentativi. Arm→IRQ e
ritorno dal watchdog sono misurati separatamente. L'inventario
paging valida foglie, permessi, guardie e lease pinned per RAM e
MMIO. La verifica K3-H usa un percorso lineare per mappe ordinate
e il confronto completo quando l'ordine manca. Gli alias delle
tabelle si cercano in un array locale ordinato, senza cache delle
autorizzazioni.

### Descrizione HPET e watchdog

Il kernel cerca la tabella HPET nella directory ACPI validata, copia
la descrizione e verifica capacità e periodo con un mapping temporaneo
in sola lettura. Il probe osserva fino a 32 comparatori. La discovery
distingue assenza e input invalido e lascia i timer disarmati.

Il watchdog possiede mapping, comparatore, route IOAPIC e IRQ fino
allo stop confermato. Seleziona una route ammessa, arma one-shot a
32 bit con readback e distingue scadenza da rollover. Su guasto
registra la fase, limita i retry e trattiene l'owner se il cleanup
non è confermato. Il boot ordinario lo usa sul BSP. Perdita LAPIC,
route alternative, recovery e rollover hanno profili di prova
separati. Fonti hardware nei sorgenti e negli originali, tra cui
Intel HPET 1.0a §§2.3.4–2.3.9 e §2.4.3.1.

### Video, VT-d e PS/2

Il framebuffer adotta metadati GOP validati e usa mapping UC con
lease e guardie. Limita coordinate, stride, area e formati RGB/BGR.
Testo e rettangoli usano batch delimitati e font offline. L'ordinaria
prepara il framebuffer se presente e lo usa per la shell PS/2. I probe di disegno e la console VirtIO con VT-d usano profili separati.
[Font e cella](../../kernel/console/video/documentation/design.md).

La console VirtIO con VT-d ha un dominio per la GPU. La presentazione
separa submit e polling, applica una scadenza e gestisce fallback GOP
e recupero. Reset e invalidazione precedono il rilascio. La geometria
segue la superficie attiva. GPU fisiche, più unità e RMRR sono fuori
dalle prove. Il resolver GPU–DRHD usa topologia PCI validata e scope
DMAR, con precedenza degli scope espliciti su INCLUDE_PCI_ALL dello
stesso segmento. Respinge ambiguità. Routing in sola lettura e
isolamento DMA hanno prove distinte. Intel VT-d 5.0 §8.3.1.

Nella sessione PS/2 il consumer scarta l'input incerto e azzera
decoder, modificatori e riga dopo un guasto recuperabile. Violazioni
di ownership o errori oltre il limite terminano la sessione.
[Runtime PS/2](../../arch/x86/kernel/drivers/input/ps2/documentation/runtime.md).
