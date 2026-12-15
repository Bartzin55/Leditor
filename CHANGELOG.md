# Changelog

## 0.12.0-alpha — 2026-12-15

- **Autocompletar** usa o QScintilla para sugerir palavras do documento ativo a partir de dois caracteres. A opção fica em Editar e permanece salva entre sessões. Use as setas para selecionar, `Tab` ou `Enter` para aceitar e `Esc` para dispensar a lista.
- **Visualizador de PDF** integrado via Qt PDF e PDFium. Abre arquivos em abas de leitura pelo menu Arquivo ou pelo explorador. Permite rolagem, zoom de 5% a 800%, seleção com o mouse e cópia com `Ctrl+C` quando há uma camada de texto. Oculta a numeração e o minimapa e mantém apenas o zoom no rodapé.
- PDFs danificados ou protegidos por senha exibem uma mensagem na aba. A visualização não modifica o arquivo original.
- **Ícones de arquivos** compartilhados pelas abas e pelo explorador. Os 11 PNGs e a lista de extensões de código-fonte ficam incorporados ao executável. Abertura e fechamento de pastas usam ícones próprios.
- Atualização da janela Sobre, da lista de atalhos, das traduções em inglês, português brasileiro e espanhol e das instruções para compilar com Qt PDF no Linux e no Windows.
- Novos testes de classificação de extensões, ícones, sugestões e leitura de PDFs.

## 0.11.0-alpha — 2026-12-14

- Terminal integrado com abas independentes, painel redimensionável, histórico, cores ANSI e ícones Unicode. Cada aba inicia o shell interativo na pasta ativa do explorador ou na pasta pessoal.
- `Ctrl+J` alterna o painel sem encerrar as sessões. `Ctrl+T` abre um terminal e `Alt+Del` fecha a aba de terminal ativa com o painel visível. `Ctrl+Shift+C` e `Ctrl+Shift+V` copiam e colam no terminal.
- Indicador verde para processos detectados e confirmação antes de interrompê-los ao fechar a aba ou sair do Leditor. Localizar e substituir e Ir para linha ficam entre o editor e o painel.
- Menu Janela com navegação entre abas de documentos por `Ctrl+Tab` e `Ctrl+Shift+Tab`. No menu Arquivo, `Ctrl+Shift+O`, `Ctrl+Shift+W` e `Ctrl+Shift+N` abrem, fecham e criam pastas.
- Correção da fonte padrão no Linux. O editor resolve a família monoespaçada e verifica a largura dos glifos antes de aplicar o nome ao QScintilla.
- Motor de terminal em Rust com `alacritty_terminal` e detecção de processos no Windows via `windows-sys`. A compilação requer Rust 1.85 ou posterior.
- Versão em Sobre, ajuda de atalhos, documentação, testes e traduções em inglês, português brasileiro e espanhol atualizados.

## 0.10.0-alpha — 2026-12-12

- **Exibir → Fontes** oferece a fonte monoespaçada do sistema e dez famílias abertas em ordem alfabética. A escolha persiste entre sessões e afeta somente o texto das abas de edição.
- O Leditor inclui as fontes e as licenças no executável. O menu reconhece arquivos TTF e OTF adicionados à pasta de fontes do usuário. A seleção de uma fonte incompatível exibe um aviso e mantém a fonte anterior.
- **Minimapa** com as cores do destaque de sintaxe da aba e do tema atuais. Texto simples mantém a representação monocromática.
- Ajustes no tema claro para o separador entre o explorador e o editor e o espaço entre a primeira aba e o botão + no Windows.
- Versão em Sobre, catálogos em inglês, português brasileiro e espanhol, documentação e testes atualizados. Os atalhos de teclado permanecem os mesmos.

## 0.9.0-alpha — 2026-12-12

- **Destaque de sintaxe** em Exibir, com detecção por nome e extensão, seleção manual por aba e cores para os temas claro e escuro. O modo Texto simples vem primeiro. Os demais modos do QScintilla aparecem em ordem alfabética.
- **Visualizador de imagens** para PNG e JPEG pelo menu Arquivo e pelo explorador. As abas de imagem são somente leitura, ocultam a numeração e o minimapa e mostram apenas o zoom no rodapé. A sessão restaura o caminho e o zoom.
- **Indentação inteligente** em Editar, ativada por padrão. Enter preserva o recuo anterior. Backspace remove uma unidade de indentação, inclusive quando Tab insere espaços.
- **Régua** opcional de 10 a 200 colunas, inicialmente oculta e configurada na coluna 80. O texto excedente aparece em vermelho sem alterar a quebra visual.
- Preferências persistentes, ajuda de atalhos, diálogo Sobre, documentação e traduções em inglês, português brasileiro e espanhol atualizados.
- Testes de detecção, troca de modos, temas, indentação, régua e imagens. O analisador de Maxima trabalha sobre uma cópia com preenchimento para evitar um erro de limite no QScintilla 2.14.1.

## 0.8.0-alpha — 2026-12-09

- **Ir para linha** no menu Exibir e no atalho Ctrl+G. A barra valida o número informado, respeita linhas lógicas com quebra visual e alterna com Localizar e substituir.
- **Minimapa** opcional à direita da aba ativa, com navegação por clique, indicação da área visível e cores do tema. A preferência começa desligada e é persistida.
- Migração para Rust das regras de edição e seleção, busca e substituição, contadores incrementais, zoom e margem, comandos do explorador, transferências de arquivos, decisões de salvamento automático e restauração de rascunhos. O formato de sessão da versão anterior foi mantido.
- Ajuda de atalhos, versão em Sobre, traduções nos três idiomas e testes de regressão atualizados.

## 0.7.0-alpha — 2026-12-08

- Temas claro, escuro e padrão do sistema em Outros, com preferência persistente e atualização das abas abertas.
- Barra Localizar e substituir com Ctrl+F, busca literal na aba ativa, realce amarelo, ocorrência atual verde, contador e diferenciação opcional de maiúsculas e minúsculas.
- Navegação a partir do trecho visível e substituição individual ou em lote com suporte a desfazer. Enter, Shift+Enter e as setas têm ações próprias nos campos da barra.
- Link clicável do repositório no diálogo Sobre, ajuda de atalhos e catálogos em inglês, português brasileiro e espanhol atualizados.

## 0.6.0-alpha — 2026-12-06

- Explorador à esquerda com raízes de sessão, ícones por tipo, expansão por clique, seleção e abertura por duplo clique.
- Novos comandos de pasta em Arquivo, botão e atalho Ctrl+D para alternar o painel, menus de contexto e atalhos específicos da árvore.
- Criação, cópia, duplicação, movimentos por recortar/colar ou arrastar, renomeação e exclusão confirmada para a lixeira. As operações protegem destinos existentes e acompanham abas afetadas.
- Arquivos incompatíveis abrem abas de aviso com título vermelho. A exclusão de um arquivo preserva o texto aberto como rascunho.
- Numeração restabelecida na margem nativa esquerda do QScintilla, com destaque da linha atual e escala do zoom.
- Ajuda de atalhos, traduções e documentação atualizadas.

## 0.5.1-alpha — 2026-12-06

- Corrigida a exibição da numeração de linhas na margem direita ao reativar a opção em Exibir.
- O rodapé mostra o zoom da aba ativa após o formato do arquivo e acompanha os ajustes por menu, teclado e rolagem.

## 0.5.0-alpha — 2026-12-06

- Salvamento automático por aba com atraso de 650 ms, substituição atômica e detecção de mudanças externas.
- Restauração local de arquivos, rascunhos, ordem das abas, seleção e zoom. Ambas as opções começam ligadas e podem ser alteradas em Outros.
- Abertura de pastas em um painel de diretórios do Qt e restauração das raízes e expansões da sessão.
- Zoom percentual do texto e da numeração à direita entre 5% e 800%, com campo editável, ações de 5 pontos, atalhos e rolagem com parada breve em 100%.
- Pares de delimitadores em negrito e sublinhado amarelo, marcadores de espaços/tabulações e guias de indentação, configuráveis em Exibir.
- Fechamento automático de delimitadores, limpeza opcional de espaços finais e ordenação alfabética de linhas ou grafemas selecionados.
- Catálogos inglês, português brasileiro e espanhol, ajuda de atalhos, documentação e testes nativos atualizados.

## 0.4.1 — 2026-12-05

- Linha atual em cinza mais claro que o fundo da área de edição, com texto claro.
- Fonte do rodapé reduzida em cerca de 10% em relação ao tamanho da interface.
- Rótulos de linha e coluna atuais corrigidos nos catálogos em português brasileiro e espanhol.

## 0.4.0-alpha — 2026-12-05

- Removida a tela de boas-vindas. A inicialização, o fechamento da última aba e a conclusão de Fechar todas deixam uma aba vazia pronta para edição. Cancelar um fechamento mantém as alterações.
- Rodapé com estatísticas do documento ou da seleção, posição do cursor, estado de gravação, UTF-8, convenção de fim de linha e formato identificado pela extensão. Totais selecionados aparecem em azul-claro.
- Menu Outros → Idioma com troca imediata entre inglês, português brasileiro e espanhol. Adicionado o catálogo espanhol e ampliados os catálogos existentes.
- Persistência por usuário das opções de exibição e indentação, idioma, zoom e geometria da janela.
- Quatro operações de conversão de caixa no menu Editar, aplicadas à seleção ou à palavra adjacente ao cursor. Suporte a Unicode e desfazer.
- Inserção de linha acima com Shift+Enter e inserção de linha abaixo com o comportamento de Enter. Lista de atalhos atualizada.
- Linha do cursor em cinza discreto, ligeiramente mais escuro que o fundo, com texto claro e numeração amarela.
- Testes nativos de regressão para contagens, seleção, conversão e inserção de linha.

## 0.3.0 — 2026-12-05

- Recortar e copiar operam sobre a linha inteira quando não há seleção. O menu Editar, os atalhos e o menu de contexto da área de texto compartilham o comportamento de recortar, copiar e colar.
- Menu de contexto das abas com Fechar, Fechar todas, Salvar, Salvar como, Duplicar e Renomear. Fechar todas pede confirmação e preserva os documentos em caso de cancelamento.
- Duplicação do conteúdo em memória e renomeação de arquivos ou de títulos de abas sem caminho.
- Reordenação por arraste com feedback visual do Qt, preservando a identidade e o estado de cada editor.
- Indentação com tabulações ou espaços, largura entre 1 e 8 (padrão 4), Tab para indentar e Shift+Tab para remover um nível. Edições de bloco participam do histórico de desfazer/refazer.
- Destaque cinza da linha atual e numeração amarela na margem.
- Catálogos inglês e português brasileiro, lista de atalhos revisada e versão da janela Sobre vinculada aos metadados do Cargo.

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
