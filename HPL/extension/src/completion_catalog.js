const HPLS_PROPERTIES = [
  { name: "background", insert: "background: #1E293B;", doc: "Colore di sfondo esadecimale (#RRGGBB)." },
  { name: "border", insert: "border: 1px;", doc: "Spessore del bordo in pixel (es. 1px, 2px)." },
  { name: "border_color", insert: "border_color: #334155;", doc: "Colore del bordo esadecimale (#RRGGBB)." },
  { name: "border_radius", insert: "border_radius: 8px;", doc: "Raggio degli angoli arrotondati con anti-aliasing." },
  { name: "shadow", insert: "shadow: 12px;", doc: "Ombra morbida esterna in pixel (es. 8px, 14px)." },
  { name: "width", insert: "width: 240px;", doc: "Larghezza fissa in pixel (omessa = riempie lo spazio rimanente)." },
  { name: "height", insert: "height: 44px;", doc: "Altezza fissa in pixel (omessa = riempie lo spazio rimanente)." },
  { name: "padding", insert: "padding: 12px;", doc: "Spaziatura interna tra bordo e figli." },
  { name: "gap", insert: "gap: 10px;", doc: "Spazio tra i componenti figli." },
  { name: "direction", insert: "direction: row;", doc: "Direzione del layout dei figli: row oppure column." },
  { name: "color", insert: "color: #F8FAFC;", doc: "Colore testo predefinito (#RRGGBB)." },
  { name: "duration", insert: "duration: 250ms;", doc: "Durata dell'animazione in millisecondi." }
];

const HPL_BUILTINS = [
  { name: "print", detail: "void print(string fmt, ...)", doc: "Stampa formattata (%d, %f, %c, %s, %%)." },
  { name: "getline", detail: "string getline() / void getline(&let var)", doc: "Legge una riga da stdin o direttamente in una variabile." },
  { name: "buffer_new", detail: "buffer buffer_new(int len)", doc: "Alloca un buffer posseduto di byte azzerati." },
  { name: "buffer_len", detail: "int buffer_len(&buffer b)", doc: "Restituisce la lunghezza in byte del buffer." },
  { name: "buffer_get", detail: "u8 buffer_get(&buffer b, int index)", doc: "Legge un byte controllando i limiti." },
  { name: "buffer_set", detail: "void buffer_set(&let buffer b, int index, u8 val)", doc: "Scrive un byte controllando i limiti." },
  { name: "buffer_copy", detail: "buffer buffer_copy(&buffer b)", doc: "Crea una copia esplicita del buffer." },
  { name: "list_new", detail: "list<T> list_new()", doc: "Crea una lista dinamica vuota (tipo inferito dal contesto)." },
  { name: "list_push", detail: "void list_push(&let list<T> xs, T value)", doc: "Aggiunge un elemento in fondo alla lista, espandendola se necessario." },
  { name: "list_pop", detail: "T list_pop(&let list<T> xs)", doc: "Rimuove e restituisce l'ultimo elemento della lista (errore se vuota)." },
  { name: "list_len", detail: "int list_len(&list<T> xs)", doc: "Restituisce il numero di elementi nella lista." },
  { name: "str_len", detail: "int str_len(string s)", doc: "Restituisce la lunghezza in byte UTF-8 della stringa." },
  { name: "str_byte_at", detail: "u8 str_byte_at(string s, int index)", doc: "Legge il byte alla posizione indicata (con controllo limiti)." },
  { name: "str_slice", detail: "string str_slice(string s, int start, int end)", doc: "Estrae una sottostringa UTF-8 nell'intervallo [start, end)." },
  { name: "str_concat", detail: "string str_concat(string a, string b)", doc: "Concatena due stringhe in una nuova stringa gestita con RC." },
  { name: "int_to_str", detail: "string int_to_str(int value)", doc: "Converte un intero i32 in stringa decimale." },
  { name: "arg_count", detail: "int arg_count()", doc: "Restituisce il numero di argomenti da riga di comando (incluso il programma)." },
  { name: "arg_get", detail: "string arg_get(int index)", doc: "Restituisce l'argomento da riga di comando all'indice indicato." },
  { name: "file_exists", detail: "bool file_exists(string path)", doc: "Verifica se il file esiste ed è leggibile." },
  { name: "file_read", detail: "string file_read(string path)", doc: "Legge l'intero contenuto testuale di un file (con quota memoria)." },
  { name: "file_write", detail: "bool file_write(string path, string content)", doc: "Scrive una stringa su file e restituisce true/false." },
  { name: "sys_exec", detail: "int sys_exec(string command)", doc: "Esegue un comando esterno e restituisce il suo codice di uscita." },
  { name: "parse_int", detail: "int parse_int(string testo)", doc: "Converte una stringa decimale in i32." },
  { name: "parse_i8", detail: "i8 parse_i8(string testo)", doc: "Converte una stringa decimale in i8." },
  { name: "parse_u16", detail: "u16 parse_u16(string testo)", doc: "Converte una stringa decimale in u16." },
  { name: "parse_i64", detail: "i64 parse_i64(string testo)", doc: "Converte una stringa decimale in i64." },
  { name: "window", detail: "window(\"Titolo\", w, h) { ... }", doc: "Apre una finestra grafica nativa HPL." },
  { name: "Container", detail: "Container id { ... }", doc: "Contenitore layout stilizzabile via #id in .hpls." },
  { name: "Rectangle", detail: "Rectangle id { ... }", doc: "Pannello/card rettangolare stilizzabile via #id in .hpls." },
  { name: "Button", detail: "Button id { ... }", doc: "Pulsante interattivo con :hover, :active e OnClick." },
  { name: "Text", detail: "Text { text: \"...\"; }", doc: "Testo ClearType configurato inline (senza ID)." },
  { name: "Image", detail: "Image [id] { ... }", doc: "Componente immagine (ID facoltativo)." },
  { name: "OnClick", detail: "OnClick { ... }", doc: "Codice HPL + animazioni eseguite al click sul pulsante." }
];

const HOVER_DOCS = new Map([
  ...HPLS_PROPERTIES.map((p) => [p.name, `**${p.name}** (HPLS)\n\n${p.doc}`]),
  ...HPL_BUILTINS.map((b) => [b.name, `**${b.detail}**\n\n${b.doc}`]),
  ["animation", "**animation** (HPL / HPLS)\n\nIn `.hpls`: `animation nome { duration: 250ms; width: 0px; }`.\nIn `OnClick`: `animation: nome();` oppure `animation { a(); b(); }`."],
  ["hover", "**:hover** (HPLS)\n\nDefinisce `background` e `border_color` con transizione fluida al passaggio del mouse."],
  ["enum", "**enum Nome { VarianteA, VarianteB }** (HPL)\n\nDefinisce un tipo enumerato chiuso, accessibile tramite `Nome.VarianteA`."],
  ["when", "**when (expr) { ... -> { ... } _ -> { ... } }** (HPL)\n\nSelezione esaustiva su `enum` e interi con controllo a tempo di compilazione."],
  ["list", "**list<T>** (HPL)\n\nLista dinamica posseduta (`list_new`, `list_push`, `list_pop`, `list_len`, `xs[i]`, `let xs[i] = v`)."]
]);

module.exports = { HPLS_PROPERTIES, HPL_BUILTINS, HOVER_DOCS };
