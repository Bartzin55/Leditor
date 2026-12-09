# Changelog

## 0.2.0-alpha — 2026-12-04

- Documentos em abas independentes, botão +, fechamento por hover e indicador amarelo de alterações.
- Reabertura seleciona a aba existente. Salvar como protege arquivos abertos em outras abas.
- Confirmação individual de salvamento para documentos novos e modificados. Cancelar a saída preserva as abas.
- Menu Edit com Undo e Redo por documento.
- Menu View com numeração de linhas lógicas e quebra visual responsiva do QScintilla.
- Menu Other com tabela de atalhos e informações da versão. Catálogo inglês atualizado.

## 0.1.0-alpha — 2026-12-04

Primeira versão do MVP com Qt 6 Widgets e QScintilla.

- Tela inicial escura com a mensagem centralizada “Open or create a file” e menu File.
- Criação de documentos Untitled em memória, abertura de arquivos UTF-8, salvamento, escolha de nome e pasta e fechamento de documento.
- Edição por QScintilla, seleção, desfazer/refazer e barras de rolagem automáticas nos dois eixos.
- Indicação de alterações no título e confirmação com Save, Don't save e Cancel ao substituir ou fechar um documento alterado, inclusive ao sair do aplicativo.
- Gravação atômica, preservação de BOM e quebras de linha e mensagens de erro para leitura ou escrita.
- Catálogo inglês do Qt Linguist incorporado ao executável.
- Projeto Cargo para Linux e Windows x64 (GNU), documentação de compilação, testes do tratamento de texto e licença GPL-3.0-or-later.
