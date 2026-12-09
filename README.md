# Leditor 0.2.0-alpha

Editor de texto UTF-8 para Linux e Windows. O editor usa Qt 6 Widgets e QScintilla 2 e funciona offline. Cada aba mantém seu documento, cursor e histórico de edição. A interface está em inglês.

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

A tela inicial exibe **Open or create a file**. O menu **File** reúne as cinco ações de arquivo.

| Ação | Comportamento |
| --- | --- |
| New file | Abre um documento vazio chamado Untitled. Ele permanece em memória até o primeiro salvamento. |
| Open file… | Abre o seletor de arquivos do Qt com integração nativa quando disponível. Valida o UTF-8 e abre uma aba. Reabrir o mesmo arquivo seleciona a aba existente. |
| Close file | Fecha a aba ativa. Ao fechar a última, volta à tela inicial. |
| Save | Grava no caminho atual. No primeiro salvamento, abre Save as. |
| Save as… | Permite escolher nome e pasta. Após a gravação, o documento passa a usar esse caminho. |

Ao fechar uma aba alterada, uma aba Untitled ainda sem caminho, ou sair do aplicativo, **Save** grava antes de continuar, **Don't save** descarta as alterações e **Cancel** mantém a edição. Cancelar o seletor de salvamento ou encontrar um erro de escrita também mantém o documento aberto.

A seleção, a área de transferência, a edição e o histórico de desfazer/refazer são do QScintilla. O botão **+** abre outra aba Untitled. O **×** aparece ao passar o mouse sobre a aba. Um ponto amarelo indica alterações desde o último salvamento. **Save as** avisa quando o destino pertence a outra aba aberta.

**Edit** desfaz (Ctrl+Z) e refaz (Ctrl+Y) na aba ativa. **View** controla a numeração de linhas (inicialmente ligada) e o word wrap (inicialmente desligado) em todas as abas, inclusive as novas. A quebra visual acompanha a largura da janela. Somente as quebras presentes no documento afetam a numeração e o arquivo salvo.

Em **Other**, **Keyboard shortcuts** lista as teclas atribuídas pelos menus e pelo QScintilla. **About** informa a versão e a data de lançamento. O campo GitHub está reservado.

## Arquivos e gravação

- Aceita arquivos regulares em UTF-8 com ou sem BOM. Preserva o BOM e as quebras de linha existentes, inclusive quando são mistas. Documentos novos são salvos sem BOM.
- Ao inserir uma linha, o editor segue a primeira quebra encontrada no documento. Na ausência de quebras, usa LF no Linux e CRLF no Windows.
- A gravação usa `QSaveFile` com substituição atômica e sem escrita direta de emergência. Se não houver permissão para criar o temporário ao lado do destino, a operação falha e o texto permanece aberto.
- O documento fica em memória. O carregador recusa arquivos de tamanho igual ou superior a 2.147.483.647 bytes por causa dos limites de posição da ponte. A capacidade prática depende também da memória disponível.

## Organização

| Local | Responsabilidade |
| --- | --- |
| `src/main.rs` | Documentos abertos e decisões de abrir, salvar, fechar ou cancelar. |
| `src/document.rs` | Leitura e validação dos bytes, BOM, convenção de fim de linha e testes. |
| `src/ui.rs` | Interface Rust para chamadas nativas síncronas. |
| `native/bridge.h` | Contrato C entre o Rust e o adaptador C++. |
| `native/window.cpp` | Widgets do Qt, diálogos, sinais e gravação com QSaveFile. |
| `native/tab_bar.h` | Abas, indicador de alteração e botão de fechamento. |
| `native/text_area.h` | Configuração do QScintilla e cálculo da extensão de rolagem com as medidas do motor. |
| `locales/translations/` | Catálogo Qt Linguist em inglês, em formatos TS e QM. |
| `build.rs` | Compilação e vinculação da ponte nativa pelo Cargo. |

## Tradução

As mensagens do aplicativo usam o contexto Qt `Leditor`. O catálogo inglês compilado está incluído no ZIP e é embutido no executável. Para atualizar os textos, use as ferramentas **lupdate** e **lrelease** do Qt Linguist:

```sh
lupdate native/window.cpp -locations none -no-obsolete -source-language en -target-language en -ts locales/translations/leditor_en.ts
# Revise as entradas no Qt Linguist antes de compilar o catálogo.
lrelease locales/translations/leditor_en.ts -qm locales/translations/leditor_en.qm
```

Os diálogos fornecidos pelo sistema operacional podem seguir o idioma e a aparência do desktop.

## Verificação

```sh
cargo test --locked --offline
cargo fmt --check
cargo clippy --all-targets -- -D warnings
```

Os testes Rust cobrem UTF-8 inválido, preservação de bytes/BOM e seleção da quebra de linha.

## Licença

O código do Leditor é disponibilizado sob **GPL-3.0-or-later**. A licença está no arquivo [LICENSE](LICENSE). Qt e QScintilla são dependências do sistema e mantêm suas respectivas licenças.
