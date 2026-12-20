# Decisioni

## Scopo
Conservare motivazioni, alternative e fonti delle scelte tecniche.

## Funzionamento
Ogni decisione ha contesto, confronto, scelta, conseguenze e fonti.
Separare fatti documentati, valutazioni progettuali e aspetti non verificati.
Prima di una feature non banale studiare almeno tre linguaggi o compilatori.
Non attribuire rimpianti ai progetti quando le fonti non li documentano.
Una modifica crea una nuova decisione che richiama quella precedente.

## Confini
Una scelta tecnologica non determina la sintassi o la semantica del linguaggio.
La presenza di un'opzione nei documenti non aggiunge una dipendenza.

## Indice
- [001: tecnologie iniziali](001_tecnologie_iniziali.md).
- [002: punto di ingresso](002_punto_di_ingresso.md).
- [003: OR logico](003_or_logico.md).
- [004: interi con suffisso](004_interi_con_suffisso.md).
- [005: nuova riga esplicita](005_nuova_riga_esplicita.md).
- [006: risultato delle funzioni](functions/006_dichiarazione_del_risultato.md).
- [007: ritorno senza valore](functions/007_ritorno_senza_valore.md).
- [008: tipi fissi e conversioni](variables/008_tipi_fissi_e_conversioni.md).
- [009: incremento](operators/009_incremento_come_istruzione.md).
- [010: condizioni e cicli](control_flow/010_condizioni_e_cicli.md).
- [011: overflow](operators/011_overflow_controllato.md).
- [012: lexer iniziale](compiler/012_lexer_iterativo.md).
- [013: regole minime](compiler/013_regole_minime_approvate.md).
- [014: parser e arene](compiler/014_parser_e_arene.md).
- [015: nome ed estensione HPL](compiler/015_nome_ed_estensione_hpl.md).
- [016: contesto dei cicli](compiler/016_contesto_dei_cicli.md).
- [017: scope delle variabili](semantic_analysis/017_scope_delle_variabili.md).
- [Decisioni semantiche successive](semantic_analysis/overview.md).
- [022: nucleo dei tipi](typing/022_nucleo_dei_tipi.md).
- [023: primo esecutore e print](runtime/023_primo_esecutore_e_print.md).
- [024: stringhe e input approvati](runtime/024_stringhe_e_input_proposta.md).
- [025: conversioni intere approvate](typing/025_conversioni_intere_proposta.md).
- [026: testo numerico in interi](runtime/026_testo_in_interi_proposta.md).
- [027: icona Windows dello strumento](tooling/027_icona_windows.md).
- [028: estensione VS Code privata](tooling/028_estensione_vscode_privata.md).
- [029: input con accesso modificabile approvato](runtime/029_input_con_accesso_modificabile_proposta.md).
- [030: IR tipizzata e strutturata](intermediate_representation/030_ir_tipizzata_strutturata.md).
- [031: esecutore IR e confronto](intermediate_representation/031_esecutore_ir_e_confronto.md).
- [032: installazione locale di hplc](tooling/032_installazione_locale_hplc.md).
- [033: moduli locali approvati](modules/033_moduli_locali_proposta.md).
- [034: codici di uscita e limiti CLI](tooling/034_codice_di_uscita_e_limiti_da_cli.md).
- [035: tipi interi e int a 32 bit](typing/035_tipi_interi_e_int_a_32_bit.md).
- [036: direzione ownership](memory/036_ownership_e_borrowing.md).
- [037: base della memoria e stringhe condivise](memory/037_base_memoria_e_compatibilita.md).
- [041: primo tipo posseduto, opzioni](memory/041_primo_tipo_posseduto_opzioni.md).
- [042: ownership di livello C, prima fase (specifica da approvare)](memory/042_ownership_livello_c_prima_fase.md).
- [043: struct e array, opzioni](memory/043_struct_e_array_opzioni.md).
- [044: struct e array, scelte dell'utente](memory/044_struct_e_array_scelte.md).
- [045: array a lunghezza fissa (prima fase)](composite_types/045_array_lunghezza_fissa.md).
- [046: backend nativo LLVM (prima fase)](compiler/046_backend_nativo_llvm.md).
- [047: tipi float, double, char e interi i8, u16](typing/047_float_double_char_e_interi.md).
- [048: operatori modulo, logici, bitwise, shift e letterali 0x/0b](typing/048_operatori_modulo_logici_bitwise_e_letterali.md).
- [049: UI dichiarativa nativa e fogli di stile .hpls](ui/049_ui_dichiarativa_e_fogli_di_stile_hpls.md).
- [050: tipi enum e selezione esaustiva when](typing/050_enum_e_when.md).
- [051: stdlib v0.1 stringhe, File I/O, args e sys_exec](runtime/051_stdlib_stringhe_file_args_exec.md).
- [052: liste dinamiche list<T>](runtime/052_liste_dinamiche.md).
- [038: piano della CFG, tappe 1-3 implementate](intermediate_representation/038_piano_grafo_del_flusso.md).
- [040: esecutore del grafo e quota delle azioni](intermediate_representation/040_esecutore_del_grafo.md).
- [039: verifica fonti CLI e interi](tooling/039_verifica_fonti_cli_e_interi.md).
