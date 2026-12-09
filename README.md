# Leditor 0.8.0-alpha

Editor de texto UTF-8 para Linux e Windows. O editor usa Qt 6 Widgets e QScintilla 2 e funciona offline. Cada aba mantém seu documento, cursor e histórico de edição. A interface está disponível em inglês, português brasileiro e espanhol. O editor abre com uma aba vazia pronta para digitar.

## Compilar e executar

Extraia o ZIP em uma pasta e abra um terminal no diretório que contém `Cargo.toml`. Com as dependências nativas instaladas, execute:

```sh
cargo run
```

O Cargo compila o controlador Rust e a ponte C++17 com Qt/QScintilla. O projeto não depende de crates externas. A compilação também funciona com `cargo run --locked --offline`. As bibliotecas dinâmicas e o plugin de plataforma do Qt precisam estar instalados na máquina que executar o programa.

### Arch Linux

Com Rust e Cargo já instalados, prepare as dependências do editor:

```sh
sudo pacman -S --needed gcc binutils qt6-base qscintilla-qt6
```

Se precisar instalar o toolchain Rust pelo pacman, o pacote é `rust`. Para usar o backend Wayland nativo, instale também `qt6-wayland`. Execute `cargo run` em sua sessão gráfica.

### Debian 13

```sh
sudo apt install cargo rustc g++ binutils qt6-base-dev qmake6 libqscintilla2-qt6-dev
cargo run
```

### Windows x64

Abra o terminal **MSYS2 UCRT64** com os pacotes do MSYS2 atualizados. Instale Rust, o compilador C++ e as bibliotecas Qt da mesma distribuição:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-rust mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-qscintilla-qt6
```

Nesse terminal, entre na pasta extraída e execute `cargo run`. O ambiente UCRT64 coloca as DLLs e as ferramentas no caminho de busca. Para gerar um executável otimizado use `cargo build --release`. O arquivo `target/release/leditor.exe` depende das DLLs desse ambiente.

O build usa `qmake6 -query` para localizar os cabeçalhos e as bibliotecas. Em uma instalação personalizada, as variáveis `QMAKE6`, `CXX` e `AR` podem indicar os executáveis correspondentes.

## Usar o editor

Na primeira execução, o editor abre uma aba **Sem título** (Untitled / Sin título). Nas execuções seguintes, pode restaurar a sessão anterior. O menu **Arquivo** reúne as ações abaixo.

| Ação | Comportamento |
| --- | --- |
| New file | Abre um documento vazio chamado Untitled. Com a restauração de sessão ligada, o rascunho pode ser recuperado antes do primeiro salvamento. |
| Open file… | Abre o seletor de arquivos do Qt com integração nativa quando disponível. Valida o UTF-8 e abre uma aba. Reabrir o mesmo arquivo seleciona a aba existente. |
| Open folder… | Abre uma pasta no painel lateral. A árvore inclui a própria raiz. Com várias pastas abertas, cada raiz tem uma aba. Expanda os diretórios e use duplo clique para abrir um arquivo no editor. |
| Close file | Fecha a aba ativa. Ao fechar a última aba, abre um novo documento vazio. |
| Save | Grava no caminho atual. No primeiro salvamento, abre Save as. |
| Save as… | Permite escolher nome e pasta. Após a gravação, o documento passa a usar esse caminho. |

Ao fechar um documento com alterações, um documento sem caminho que recebeu um nome ou ao sair com a restauração de sessão desligada, **Save** grava antes de continuar, **Don't save** descarta as alterações e **Cancel** mantém a edição. Cancelar o seletor de salvamento ou encontrar um erro de escrita também mantém o documento aberto. Uma aba vazia, sem alterações e com o título padrão fecha diretamente.

A seleção, a área de transferência, a edição e o histórico de desfazer/refazer são do QScintilla. O botão **+** abre outra aba Untitled. O **×** aparece ao passar o mouse sobre a aba. Um ponto amarelo indica alterações desde o último salvamento. **Save as** avisa quando o destino pertence a outra aba aberta.

### Abas e menus de contexto

Arraste uma aba horizontalmente para mudar sua posição. Durante o arraste, a aba acompanha o ponteiro e as vizinhas abrem espaço para ela. O editor preserva a aba ativa, a seleção e o histórico de cada documento.

O clique direito em uma aba oferece **Fechar**, **Fechar todas**, **Salvar**, **Salvar como**, **Duplicar** e **Renomear**. Cada ação individual opera sobre a aba clicada. **Fechar todas** pede confirmação e verifica os documentos antes de remover a primeira aba. Se cancelar um dos prompts, as abas continuam abertas. Arquivos já salvos durante a operação continuam salvos. Ao concluir, o editor deixa uma única aba nova aberta.

**Duplicar** abre uma aba sem caminho com o conteúdo atual, inclusive alterações pendentes. **Salvar como** em outro caminho mantém o arquivo anterior no disco e associa a aba à cópia. **Renomear** altera o nome do arquivo na mesma pasta e preserva as edições pendentes. Em um documento sem caminho, altera o título da aba e sugere esse nome no primeiro salvamento.

### Área de edição

| Comando | Comportamento |
| --- | --- |
| Ctrl+X / Ctrl+C | Recorta ou copia a seleção. Sem seleção, usa a linha lógica inteira, inclusive sua quebra quando presente. |
| Ctrl+V | Cola no cursor ou sobre a seleção. |
| Tab | Insere uma tabulação literal por padrão. Com **Editar → Converter tabulações em espaços**, insere a quantidade configurada. Em seleções de várias linhas, indenta o bloco. |
| Enter / Editar → Inserir linha abaixo | Insere a quebra de linha no cursor. No meio de uma linha, o trecho à direita passa para a seguinte. |
| Shift+Enter / Editar → Inserir linha acima | Abre uma linha vazia acima da linha do cursor e move o cursor para ela. O comando mantém o conteúdo da linha original. |
| Shift+Tab | Remove até um nível de indentação inicial da linha atual ou das linhas selecionadas. Aceita espaços, tabulações e prefixos mistos. |
| Ctrl+Z / Ctrl+Y | Desfaz ou refaz uma edição, inclusive a alteração de indentação de um bloco inteiro. |

**Editar → Número de espaços** aceita de 1 a 8 e começa em 4. Esse valor também define a largura visual das tabulações literais. As opções se aplicam às abas atuais e às abertas durante a sessão. Recortar, Copiar e Colar têm o mesmo comportamento pelo teclado, pelo menu Editar e pelo menu de contexto da edição.

A linha do cursor tem fundo cinza ligeiramente mais claro que a área de edição, texto claro e número amarelo quando a numeração está visível. **View** controla a numeração de linhas (inicialmente ligada) e o word wrap (inicialmente desligado) em todas as abas, inclusive as novas. A quebra visual acompanha a largura da janela. Somente as quebras presentes no documento afetam a numeração e o arquivo salvo.

Em **Other**, **Keyboard shortcuts** lista as teclas atribuídas pelos menus e pelo QScintilla. **About** informa a versão e a data de lançamento. O link do GitHub abre o repositório no navegador padrão.

### Converter maiúsculas e minúsculas

Em **Editar → Converter maiúsculas e minúsculas**, escolha a primeira letra, a primeira letra de cada palavra, o trecho inteiro em maiúsculas ou o trecho inteiro em minúsculas. As duas primeiras opções preservam o restante das letras. A conversão aceita acentos e letras cuja transformação muda o comprimento, como ß → SS.

O comando atua sobre a seleção. Sem seleção, usa a palavra sob o cursor, inclusive quando o cursor está imediatamente antes da primeira letra ou depois da última. Um cursor isolado entre espaços deixa o texto intacto. Cada conversão pode ser desfeita em uma operação.

### Rodapé

| Campo | Como é calculado |
| --- | --- |
| Lin / Ln | Quantidade de linhas lógicas do documento. Uma linha vazia após a última quebra também conta. Com seleção, conta as linhas atingidas pelo trecho. Uma seleção que termina no início da próxima linha exclui essa linha. |
| Col | Largura em colunas da linha mais longa. Com seleção, usa a maior largura entre os trechos selecionados de cada linha. A largura configurada das tabulações entra no cálculo. |
| Car / Ch | Quantidade de pontos de código Unicode. Um emoji simples conta como um caractere. LF conta como um, CRLF como dois. O BOM é preservado no arquivo e fica fora da contagem do texto. |
| Linha atual / Coluna atual | Posição no documento, começando em 1. A quebra visual de linha mantém a numeração lógica. |
| Status | Um aviso amarelo indica alterações pendentes. Durante a escrita aparece o símbolo de salvamento. O campo fica vazio quando o documento está em dia. |
| Codificação, EOL, formato e zoom | O editor trabalha em UTF-8. EOL mostra a convenção para novas quebras (LF, CRLF ou CR para arquivos antigos). O formato é identificado pela extensão do nome, por exemplo Markdown (.md), C (.c) ou Rust (.rs). À direita do formato, o rodapé mostra o percentual de zoom da aba ativa. |

Com uma seleção ativa, somente os três primeiros contadores ficam em azul. A posição do cursor continua identificando a extremidade ativa da seleção.

### Idioma e preferências

**Outros → Idioma** alterna imediatamente entre English, Português (Brasil) e Español. Os arquivos abertos mantêm conteúdo, seleção e histórico. Na primeira execução, o editor acompanha o idioma da interface do sistema quando há uma tradução correspondente e usa inglês nos demais casos.

O Leditor salva as preferências por usuário usando o QSettings do Qt. Idioma, quebra automática, numeração de linhas, conversão de tabulações, largura da indentação, zoom usado para novas abas e geometria da janela são restaurados na próxima execução. No Linux, a configuração normalmente fica em `~/.config/Leditor/Leditor.conf` (ou sob `XDG_CONFIG_HOME`). No Windows, o Qt usa o registro do usuário em `HKEY_CURRENT_USER\Software\Leditor\Leditor`.

### Temas

Em **Outros → Temas**, escolha **Padrão do sistema**, **Tema claro** ou **Tema escuro**. O padrão inicial acompanha a aparência informada pelo sistema ao Qt. A escolha é salva e vale para todas as abas, o explorador, a barra de busca, o rodapé e os diálogos do aplicativo.

### Ir para linha e minimapa

**Exibir → Ir para linha** ou **Ctrl+G** abre a barra abaixo do editor. O campo começa com a linha atual já selecionada. Digite um número entre 1 e o total indicado e pressione **Enter** ou clique em **Ir para linha**. O cursor vai ao início da linha e o editor volta a receber a digitação. Uma entrada inválida mantém a barra aberta e preserva o cursor. O botão **×** ou um segundo **Ctrl+G** fecha a barra. Abrir **Ctrl+F** alterna para a busca, e **Ctrl+G** faz o caminho inverso.

**Exibir → Minimapa** mostra uma miniatura à direita do documento ativo. A faixa colorida indica o trecho visível. Um clique leva o cursor à linha e coluna representadas. O mapa considera linhas lógicas, tabulações e o tema atual. Em documentos maiores que o painel, distribui as amostras entre a primeira e a última linha. A opção começa desligada e sua escolha é salva.

### Localizar e substituir

**Ctrl+F** ou **Editar → Localizar e substituir** abre a barra abaixo da área de edição e coloca o foco no campo **Localizar**. A busca é literal, percorre a aba ativa e ignora diferenças entre maiúsculas e minúsculas por padrão. A caixa à direita permite diferenciá-las e lembra a escolha na próxima abertura.

As ocorrências ficam amarelas e a atual fica verde. A busca começa perto do cursor quando ele está na área visível, ou perto do trecho exibido quando você rolou o documento. As setas percorrem os resultados de forma circular. O contador mostra a posição atual e o total.

| Foco | Tecla | Ação |
| --- | --- | --- |
| Localizar ou Substituir | ↑ / ↓ | Alternar entre os campos. |
| Localizar | Enter / Shift+Enter | Ir à próxima ocorrência ou à anterior. |
| Substituir | Enter / Shift+Enter | Substituir a atual ou todas as ocorrências da aba. |
| Barra ou editor | Ctrl+F | Fechar ou abrir a barra. |

O campo de substituição pode ficar vazio para remover as ocorrências. **Substituir tudo** atua sobre o conjunto encontrado antes da operação e pode ser desfeito com um único comando no editor. A barra informa quantas substituições fez. Nos ambientes que permitem reposicionar o ponteiro, abrir a barra também o leva ao campo Localizar.

Em **Outros → Sobre**, o link do repositório abre no navegador padrão.

### Salvamento automático e sessão

Em **Outros**, **Salvamento automático** e **Restaurar sessão** começam ligados. Desligar o salvamento desmarca a restauração e desabilita sua caixa. Ao religar o salvamento, você pode marcar a restauração novamente.

- Cada aba com um caminho próprio é salva após **650 ms** sem novas alterações, inclusive em segundo plano. A gravação usa arquivo temporário e substituição atômica, preservando BOM e quebras de linha. Antes de substituir o arquivo automaticamente, o editor compara seu conteúdo com a última versão que abriu ou gravou.
- Em caso de erro ou alteração externa, a aba conserva o texto editado. O rodapé indica a falha, com o motivo na dica do aviso. Uma nova edição tenta o salvamento novamente. Use **Salvar como** para gravar em outro destino. O salvamento manual de um arquivo alterado externamente pede confirmação.
- Com a restauração ligada, a sessão guarda a ordem das abas, a aba ativa, a seleção, o zoom, as pastas abertas e os diretórios expandidos. Abas sem nome ou ainda pendentes incluem seu conteúdo UTF-8 na cópia de recuperação. A atualização ocorre após uma breve pausa e novamente ao sair. Uma aba sem caminho continua pedindo um destino no primeiro **Salvar**.
- Ao sair, o editor conclui as gravações pendentes e registra a sessão. Se um arquivo tiver mudado no disco, a edição pendente é recuperada com proteção contra substituição automática. Se o caminho já não puder ser aberto, o rascunho disponível volta em uma aba independente. Caminhos indisponíveis sem rascunho são informados e tentados na próxima abertura.
- O fechamento explícito de abas continua respeitando **Salvar**, **Não salvar** e **Cancelar**. Com a restauração desligada, sair volta a usar os prompts individuais. Se a sessão não puder ser gravada, a janela fica aberta.
- A sessão é local ao usuário, em `session.cbor` na pasta de dados do aplicativo indicada pelo Qt. Uma instância por vez escreve nesse arquivo. Uma segunda instância informa que usará os prompts normais. Desativar **Restaurar sessão** encerra a recuperação e remove o registro da sessão dessa janela.

### Zoom e exibição

**Exibir → Zoom** aceita percentuais inteiros de **5% a 800%**. O padrão é **100%**. O texto e a numeração à esquerda da aba ativa usam a mesma escala. O último percentual escolhido é o padrão para novas abas.

| Comando | Efeito |
| --- | --- |
| Ctrl + sinal de mais / Aumentar zoom | Soma 5 pontos percentuais. |
| Ctrl + sinal de menos / Diminuir zoom | Subtrai 5 pontos percentuais. |
| Ctrl + sinal de igual / Redefinir zoom | Retorna a 100%. |
| Ctrl + rolagem | Ajusta o zoom conforme o deslocamento da roda ou do touchpad. Ao cruzar 100%, a rolagem para brevemente nesse valor. |

Em **Exibir**, é possível alternar separadamente o realce dos pares de parênteses, colchetes e chaves, os marcadores de espaços e tabulações e as guias verticais de indentação. As três opções começam ligadas. O par junto ao cursor recebe negrito e sublinhado amarelo.

### Delimitadores, espaços finais e ordenação

- **Fechar delimitadores automaticamente** começa ligado. Digitar um delimitador de abertura insere o par e deixa o cursor no meio. Com texto selecionado, o par envolve a seleção. Digitar o fechamento que já está junto ao cursor avança sobre ele. São aceitos parênteses, colchetes, chaves e aspas simples e duplas.
- **Remover espaços no fim das linhas ao salvar** começa desligado. Quando ativado, remove espaços e tabulações finais, mantendo as quebras de linha. No salvamento em segundo plano, espaços que você ainda está digitando no fim da linha são conservados até mudar de linha ou salvar explicitamente.
- **Ordenar linhas selecionadas** ordena as linhas lógicas atingidas pela seleção e conserva a sequência original de separadores LF, CRLF ou CR.
- **Ordenar caracteres selecionados** ordena os grafemas da seleção, mantendo acentos combinantes e sequências de emoji unidos. As quebras de linha mantêm o lugar. Ambas as ordenações seguem a comparação alfabética da localidade do sistema, ignoram diferenças de caixa e podem ser desfeitas em uma única operação.

## Explorador de arquivos

**Arquivo → Abrir pasta** adiciona uma raiz ao painel esquerdo. **Nova pasta** permite escolher a pasta pai e abre a pasta criada no explorador. **Fechar pasta** remove a raiz atual do painel e mantém as abas de documentos. O botão de seta e **Ctrl+D** ocultam ou mostram o painel. A restauração de sessão mantém as raízes abertas.

Um clique seleciona um item e expande ou recolhe uma pasta. Um duplo clique em arquivo abre uma aba ou ativa a aba existente. O modelo de arquivos do Qt acompanha mudanças no disco. Arquivos incompatíveis abrem uma aba de aviso com título vermelho tanto pelo explorador quanto pelo seletor de arquivos.

Os botões de criação usam a pasta selecionada ou a pasta que contém o arquivo selecionado. O menu de contexto permite criar, renomear, recortar, copiar, colar, duplicar arquivos, excluir e copiar caminhos. O caminho relativo inclui a raiz, por exemplo `Projeto//src/main.c`. Duplicatas recebem um sufixo numérico, como `texto-2.txt`.

| Atalho com foco na árvore | Ação |
| --- | --- |
| Ctrl+C / Ctrl+X / Ctrl+V | Copiar, recortar ou colar o item. |
| F2 ou F12 | Renomear o item selecionado. |
| Delete | Confirmar o envio à lixeira. |

Arraste um item sobre uma pasta para movê-lo. O contorno azul identifica o destino. A gravação recusa conflitos de nome. Cópias de diretórios são preparadas em uma pasta temporária antes de aparecerem no destino. Movimentos entre sistemas de arquivos são recusados quando não há renomeação atômica. Se a lixeira estiver indisponível, o editor informa o erro e conserva o original. Mover ou renomear pelo explorador atualiza os caminhos nas abas. Excluir o arquivo mantém o texto aberto como rascunho, inclusive quando a exclusão acontece em outro aplicativo.

## Arquivos e gravação

- Aceita arquivos regulares em UTF-8 com ou sem BOM. Preserva o BOM e as quebras de linha existentes, inclusive quando são mistas. Documentos novos são salvos sem BOM.
- Ao inserir uma linha, o editor segue a primeira quebra encontrada no documento. Na ausência de quebras, usa LF no Linux e CRLF no Windows.
- A gravação usa `QSaveFile` com substituição atômica e sem escrita direta de emergência. Se não houver permissão para criar o temporário ao lado do destino, a operação falha e o texto permanece aberto.
- O documento fica em memória. O carregador recusa arquivos de tamanho igual ou superior a 2.147.483.647 bytes por causa dos limites de posição da ponte. A capacidade prática depende também da memória disponível.

## Organização

| Local | Responsabilidade |
| --- | --- |
| `src/main.rs`, `src/document.rs`, `src/ui.rs` | Ciclo de vida das abas, abertura, validação UTF-8, convenções de fim de linha, comandos de salvar, fechar e renomear e chamadas síncronas à interface. |
| `src/engine/edits.rs` e `transform.rs` | Indentação, delimitadores, conversões Unicode, ordenação, limpeza de espaços e transações de desfazer do Scintilla. |
| `src/engine/search.rs` e `navigation.rs` | Ocorrências, realce, substituições, salto por linha e projeção do minimapa. O Scintilla faz a busca e posiciona o cursor. |
| `src/engine/stats.rs`, `viewport.rs` e `format.rs` | Contagens incrementais do rodapé, margem de numeração, extensão de rolagem, zoom com a roda e rótulos de formato. |
| `src/explorer.rs`, `src/engine/files.rs` e `src/file_kind.rs` | Comandos do explorador, classificação de arquivos, validação de nomes, cópias em área temporária e movimentações sem sobrescrita. |
| `src/session.rs` | Decisões de salvamento automático, recuperação de rascunhos, conflitos com a revisão em disco, seleção e zoom restaurados. |
| `native/` | Widgets, menus, eventos, temas e integração com Qt/QScintilla. O Qt fornece a área de transferência, lixeira, diálogos, monitoramento de diretórios, colação, segmentação Unicode, arquivo atômico, bloqueio e serialização CBOR da sessão. |
| `native/bridge.h` e `native/engine.h` | Contratos entre as linguagens. As chamadas usam a thread gráfica. A ponte lê o documento do QScintilla, preservando um único histórico de edição. |
| `locales/translations/` | Catálogos Qt Linguist em inglês, português brasileiro e espanhol, em TS e QM. |
| `tests/` e `build.rs` | Verificações de integração e compilação da interface nativa pelo Cargo. |

## Tradução

As mensagens do aplicativo usam o contexto Qt `Leditor`. Os catálogos compilados estão incluídos no ZIP e são embutidos no executável. Para atualizar os textos, use as ferramentas **lupdate** e **lrelease** do Qt Linguist:

```sh
for lang in en pt_BR es; do
    lupdate native -locations none -source-language en -target-language "$lang" -ts "locales/translations/leditor_$lang.ts"
done
# Após revisar as traduções no Qt Linguist:
lrelease locales/translations/leditor_en.ts
lrelease locales/translations/leditor_pt_BR.ts
lrelease locales/translations/leditor_es.ts
```

Os textos do próprio Qt e do QScintilla usam os catálogos dessas bibliotecas quando instalados. Os diálogos nativos de arquivo podem seguir o idioma e a aparência do sistema operacional.

## Verificação

```sh
cargo test --locked --offline
cargo fmt --check
cargo clippy --all-targets -- -D warnings
```

Os testes Rust cobrem documentos UTF-8, BOM, quebras de linha, proteção de destinos, formatos, intervalos de linhas e coordenadas do minimapa. No Linux, execute também as quatro suítes nativas a partir da raiz do projeto:

```sh
sh tests/native-checks.sh
```

O script compila o mesmo núcleo Rust usado pelo editor, vincula os testes às bibliotecas Qt e QScintilla da instalação e usa a plataforma gráfica `offscreen` por padrão. As suítes exercitam edição, operações de arquivo, busca e substituição, salto por linha e minimapa.

## Licença

O código do Leditor é disponibilizado sob **GPL-3.0-or-later**. A licença está no arquivo [LICENSE](LICENSE). Qt e QScintilla são dependências do sistema e mantêm suas respectivas licenças.
