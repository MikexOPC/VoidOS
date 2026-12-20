# 049 — UI dichiarativa nativa e fogli di stile `.hpls`

## Contesto
HPL punta a permettere la creazione di interfacce grafiche desktop (es. app stile IDE/agent) e in futuro interfacce a basso livello su framebuffer senza dipendenze esterne, mantenendo semplice l'esperienza d'uso tramite separazione tra struttura/logica (`.hpl`) e stile/animazioni (`.hpls`).

## Opzioni studiate (3 sistemi)
- **Slint (`.slint`)**: UI dichiarativa compilata in codice nativo, zero browser, ottime prestazioni e controllo statico degli errori; limita pero' la logica imperativa dentro un DSL separato che richiede binding verso Rust/C++.
- **HTML + CSS**: separazione netta tra struttura (HTML) e stile/animazioni (CSS `#id`), molto intuitiva; paga pero' un runtime pesante (DOM + parser CSS dinamico + motore browser), inadatto a programmi nativi leggeri o OS.
- **QML / SwiftUI**: albero dichiarativo integrato con la logica e animazioni su proprieta'; ottimo per prototipare, ma nei runtime dinamici (QML) gli errori di proprieta' o tipi emergono solo a runtime.

## Decisione (regole approvate dall'utente)
1. **Collegamento**: `#use "style.hpls";` (con `;`, coerente con i moduli `.hpl`). Il file `.hpls` viene letto, analizzato e validato a tempo di compilazione da `hplc`.
2. **Componenti grezzi in `.hpl`** dentro `window("titolo", w, h) { ... }`:
   - `Container <id> { ... }`, `Rectangle <id> { ... }`, `Button <id> { ... }` (con ID).
   - `Text { ... }` (senza ID, configurato solo inline).
   - `Image { ... }` oppure `Image <id> { ... }` (ID facoltativo).
   - Proprieta' inline `chiave: valore;` con unita' esplicite (`px`, `ms`; in futuro `%` e altre).
3. **Precedenza stile e diagnostica**: se una proprieta' e' dichiarata sia inline in `.hpl` sia in `.hpls`, vince la dichiarazione inline in `.hpl` e il compilatore emette un **warning** esplicito sulla doppia dichiarazione.
4. **Eventi `OnClick { ... }`**: accetta normale codice HPL (`let`, `if`, `print`, funzioni) insieme ad avvio animazioni:
   - singola: `animation: close_slidebar();`
   - multipla: `animation { close_slidebar(); open_slidebar(); }`
5. **Fogli di stile `.hpls`**: selettori `#id { ... }` con proprieta' di stile (`background`, `border`, `border_radius`, `padding`, ecc.) e blocchi animazione interni:
   - `animation <nome> { duration: 250ms; width: 0px; ... }`
6. **Rendering nativo zero-dipendenze**: framebuffer software `u32` (`0xRRGGBB`) condivisibile tra desktop e basso livello, con ponte Win32 minimale (`user32`/`gdi32`) nel backend nativo LLVM (`hplc build`).

## Piano incrementale
- **Fase 1**: parser + validatore `.hpls` (proprieta' base + warning doppia dichiarazione) + `window`, `Container`, `Rectangle`, `Button`, `Text`, `OnClick` (codice HPL) + finestra Win32 reale su framebuffer software con font bitmap integrato.
- **Fase 2**: layout automatico (`row`/`column`, `padding`, `gap`, allineamenti), `:hover`, `border`, `border_radius`.
- **Fase 3**: blocco `animation <nome> { ... }` + `animation: nome();` / `animation { ... }` con interpolazione temporizzata per frame.
- **Fase 4**: `Image` (caricamento immagini/icone) e widget aggiuntivi per app complesse (input testo, scroll).

## Conseguenze
- La UI e' compilata staticamente con errori e warning a tempo di compilazione e zero librerie esterne.
- Il nucleo del linguaggio (`.hpl` senza `window`) resta indipendente e leggero per uso CLI e basso livello.
