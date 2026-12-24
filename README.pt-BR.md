<p align="center">
  <img src="docs/art.jpeg" alt="Attack Shark R1 Unofficial — utilitário de configuração para Linux para o mouse Attack Shark R1" width="100%">
</p>

<p align="center">
  <a href="README.md">English</a> · <strong>Português (Brasil)</strong>
</p>

# Attack Shark R1 Unofficial

<p align="center">
  <a href="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/actions/workflows/build.yml"><img src="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/actions/workflows/build.yml/badge.svg" alt="Build and test"></a>
  <a href="https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/releases/tag/v0.1.0-alpha.2"><img src="https://img.shields.io/badge/version-0.1.0--alpha.2-orange" alt="Versão 0.1.0-alpha.2"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="Licença MIT"></a>
  <img src="https://img.shields.io/badge/platform-Linux-lightgrey" alt="Plataforma: Linux">
</p>

> Um utilitário leve de configuração para Linux para o mouse gamer Attack Shark R1.

O **Attack Shark R1 Unofficial** é uma aplicação desktop independente para configurar e monitorar o Attack Shark R1 no Linux. Ele oferece uma interface Qt escura e responsiva para configurações do dispositivo, estágios de DPI, gerenciamento de energia, iluminação, status da bateria e integração com o sistema, comunicando-se diretamente com o mouse via USB.

O código atual é uma implementação independente organizada em camadas próprias de núcleo, hardware, aplicação e interface. O comportamento do protocolo foi validado com o dispositivo físico e complementado por documentação pública de engenharia reversa. Consulte [docs/PROVENANCE.md](docs/PROVENANCE.md) para a auditoria completa de procedência e [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) para o desenho dos módulos.

> **Projeto não oficial.** Este projeto é independente e mantido pela comunidade. Não é afiliado, endossado, patrocinado ou associado à Attack Shark, à Guangzhou Shijunxingcheng Electronics Technology Co., Ltd. ou à PixArt Imaging Inc. Nomes de produtos e marcas registradas pertencem aos seus respectivos proprietários.

## Funcionalidades

### Dispositivo e bateria
- Detecta dispositivos Attack Shark pelo vendor ID USB (`0x1d57`), incluindo o receptor sem fio (`fa60`), o modo com fio (`fa61`) e o ID com fio mais antigo (`fa55`).
- Prioriza a interface com fio quando o cabo está conectado e oferece seleção manual de dispositivo, atualização e opção **Show All**.
- Decodifica os quadros de bateria do Attack Shark R1/X6 (`03 10 40`, `03 10 60`) e o formato de quadro do X11 (`03 55 40 01`).
- A barra de título e a bandeja mostram o nível informado pelo receptor. Passe o ponteiro sobre a indicação para ver os bytes e o horário. A leitura sem fio é renovada a cada 60 segundos. Cada nível do R1 equivale a 10 pontos percentuais no decodificador; os limites reais de descarga são desconhecidos.
- USB indica conexão por cabo. Nessa interface, não foi possível confirmar o carregamento nem o percentual. Ao trocar a conexão, a interface descarta a leitura anterior.

### Desempenho
- Polling rate: 125 Hz, 250 Hz, 500 Hz e 1000 Hz.
- Tempo de resposta das teclas: 4–50 ms em passos de 2 ms.
- Controles de Angle Snap e Ripple Control.
- Seis estágios com 310 valores nominais distintos de DPI. O valor é arredondado para baixo em passos de 50 até 10000, 100 até 20000 e 200 até 22000. Clique no rótulo do estágio para selecioná-lo. A leitura confirma o valor codificado; aferir a sensibilidade absoluta exige medir o deslocamento físico.
- **Read from mouse** lê do dispositivo as configurações atuais de polling, DPI, energia e iluminação pelo handshake do Relatório `0xA0` e preenche o editor com elas. O handshake começa com um relatório de preparação `SET_FEATURE(0xA0)` e depois usa `GET_FEATURE`; ele nunca grava nem altera configurações armazenadas.

### Energia e iluminação
- Temporizador de suspensão (1–30 minutos) e de suspensão profunda (1–60 minutos).
- Seletor de modo de iluminação: Disabled, Breathing, Neon e Color Breathing.

> **A iluminação é armazenada, mas não é visível em toda unidade.** O firmware
> aceita e guarda o modo, porém a R1 de 2,4 GHz usada neste projeto não tem LED
> endereçável — nada muda no mouse em nenhum modo. O software oficial da R1
> esconde o recurso pelo mesmo motivo; iluminação endereçável é da família X11.
> A interface chama o campo de "Stored lighting mode" e avisa isso.

### Configurações e integração com o sistema
- Seleção de dispositivo, atualização da lista e opção **Show All**. **Show All** serve apenas para inspeção: dispositivos que não são mouses Attack Shark suportados aparecem com o sufixo `— unsupported` e não podem receber escrita nem leitura de bateria.
- Perfis integrados: **Default**, **Efficiency**, **Workstation** e **Performance**.
- **Minimize to System Tray** com ações Show/Hide e Quit.
- **Run at startup** por meio de uma entrada de autostart XDG.
- Configurações em etapas com **Cancel** / **OK**.
- Instância única: ao abrir o aplicativo novamente, a janela existente é focalizada.
- Utilitário headless `attackshark-r1-unofficial-apply` para reaplicar as configurações salvas sem abrir a interface gráfica.
- Acesso por teclado: `Ctrl+Q` encerra e `Escape` fecha a janela; encerrar durante um Apply ou uma leitura aguarda a operação terminar.

### Interface
- Janela escura sem moldura, com barra de título própria e redimensionamento pelas bordas e cantos.
- Três páginas: **Performance**, **Power & LED** e **Settings**.
- Layout responsivo que escala tipografia, ícones, controles, cards, margens e espaçamentos de janelas compactas (mínimo 640×440) até 4K/tela cheia. A rolagem vertical aparece apenas quando necessário.
- Cores de texto secundárias atingem contraste WCAG AA (≥ 4,5:1) sobre os fundos do card e da janela, e a fonte da interface recorre a Noto Sans, DejaVu Sans ou Liberation Sans quando Open Sans não está instalada.
- Interface em inglês.

## Interface

<p align="center">
  <img src="docs/screenshots/performance.png" alt="Página Performance do Attack Shark R1 Unofficial no tamanho de referência 1336×754" width="100%">
</p>

<p align="center"><em>Página Performance no tamanho de referência 1336×754.</em></p>

## Tecnologias

- **C++17**
- **Qt Widgets**, com Qt Network para IPC de instância única e Qt Concurrent para leitura de bateria em segundo plano
- **CMake** 3.16+
- **libudev** para descoberta de dispositivos de entrada
- **libusb-1.0** para transferências USB de controle e interrupção

## Requisitos

- Sessão desktop Linux (X11 ou Wayland; a integração com a bandeja exige suporte a system tray / StatusNotifier).
- Compilador com suporte a C++17, CMake 3.16 ou superior e `pkg-config`.
- Pacotes de desenvolvimento do Qt Widgets, Qt Network e Qt Concurrent. Os arquivos de build suportam Qt 5 e Qt 6; esta branch é desenvolvida e validada com Qt 6.
- Pacotes de desenvolvimento de `libudev` e `libusb-1.0`.
- Permissão para acessar a interface USB do mouse. O instalador inclui uma regra udev (`packaging/99-attackshark-r1.rules`) que concede acesso à sessão ativa via `uaccess`; consulte [Permissões USB](#permissões-usb).

No Arch Linux / CachyOS, os pacotes usados no desenvolvimento são:

```sh
sudo pacman -S --needed cmake base-devel pkg-config qt6-base libusb systemd-libs
```

Em outras distribuições, instale os pacotes equivalentes de desenvolvimento do Qt, CMake, `pkg-config`, libudev e libusb-1.0.

## Instalação

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
sudo cmake --install build
```

Isso instala:

- `attackshark-r1-unofficial` — aplicativo gráfico
- `attackshark-r1-unofficial-apply` — utilitário headless de configurações
- `attackshark-r1-unofficial.desktop` — entrada de desktop
- `attackshark-r1-unofficial.png` — ícone do aplicativo
- `99-attackshark-r1.rules` — regra udev para acesso USB sem root

em `/usr/local` por padrão. A regra udev só é instalada em prefixos de sistema
(`/usr` e `/usr/local`, ambos lidos pelo udev); use
`-DR1_INSTALL_UDEV_RULES=ON` para forçá-la ou `=OFF` para ignorá-la. Ela sempre
vai para `<prefix>/lib/udev/rules.d`, mesmo quando a distribuição compila com
`-DCMAKE_INSTALL_LIBDIR=lib64` (o udev nunca lê `lib64`). Depois de
instalar ou remover a regra, recarregue o udev:

```sh
sudo udevadm control --reload-rules
sudo udevadm trigger
```

Para uma instalação por usuário, sem root:

```sh
cmake -B build -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j$(nproc)
cmake --install build
```

Isso instala `~/.local/bin/attackshark-r1-unofficial` e a entrada de menu em
`~/.local/share/applications`; a regra udev é omitida porque o udev não lê
diretórios por usuário.

Para remover os arquivos instalados:

```sh
sudo cmake --build build --target uninstall
```

### Permissões USB

O aplicativo se comunica com o mouse via libusb e precisa de acesso de escrita ao
nó USB. A regra `packaging/99-attackshark-r1.rules` concede esse acesso ao
usuário conectado localmente com `TAG+="uaccess"` (em vez do mais amplo
`MODE="0666"`), cobrindo o receptor sem fio (`1d57:fa60`), o cabo com fio
(`1d57:fa61`) e o ID com fio mais antigo (`1d57:fa55`).

A regra é instalada em `<prefix>/lib/udev/rules.d`. Instalando em `/usr/local`,
o arquivo fica em `/usr/local/lib/udev/rules.d`, que o udev lê nativamente. Para
uma configuração portátil, copie também para `/etc/udev/rules.d` e recarregue o
udev. Com a regra ativa, o aplicativo não precisa rodar como root; quando
iniciado por `sudo`/`pkexec`, ele retorna ao usuário do desktop antes de abrir a
janela.

## Utilização

Abra o **Attack Shark R1 Unofficial** pelo menu de aplicativos ou execute:

```sh
attackshark-r1-unofficial
```

- **Performance**: escolha polling rate, tempo de resposta das teclas, Angle Snap, Ripple Control e valores de DPI. Clicar em um estágio de DPI apenas o seleciona (a barra de título mostra uma dica); pressione **Apply** para enviar a seleção e os demais valores ao mouse. **Read from mouse** carrega as configurações atuais do dispositivo no editor sem alterar configurações armazenadas (o handshake `0xA0` envia um preâmbulo de consulta via `SET_FEATURE` seguido de leituras `GET_FEATURE`).
- **Power & LED**: ajuste os temporizadores de suspensão e suspensão profunda e selecione o modo de LED. Pressione **Apply** para enviá-los ao mouse.
- **Settings**: escolha o dispositivo, ative opcionalmente **Show All** (somente inspeção — dispositivos que não são Attack Shark aparecem como `— unsupported` e não podem receber escrita), aplique um perfil e alterne **Minimize to System Tray** ou **Run at startup**. Use **Cancel** para descartar alterações pendentes ou **OK** para salvá-las. O botão **Apply** do perfil aplica o preset selecionado imediatamente.

Ao abrir, a interface lê o mouse e preenche o editor sem salvar essa leitura. O botão **Read from mouse** também salva o estado lido no arquivo local. Se o mouse mudou desde a leitura, Apply interrompe antes de enviar configurações. Em caso de falha, o arquivo mantém os valores anteriores. Se a restauração falhar, o mouse pode ter mudado: interrompa as escritas e leia o estado antes de decidir como recuperá-lo.

As configurações são armazenadas com Qt `QSettings` em:

```text
~/.config/AttackSharkR1Unofficial/app.conf
```

Quando **Run at startup** está ativado, o aplicativo cria:

```text
~/.config/autostart/attackshark-r1-unofficial.desktop
```

Para reaplicar as configurações salvas sem abrir a interface gráfica:

```sh
attackshark-r1-unofficial-apply
```

O utilitário aplica as configurações salvas ao caminho de dispositivo salvo. Sem caminho salvo, exige um único dispositivo compatível. Use `--version` em qualquer um dos executáveis para ver a revisão informada na compilação (`-DR1_REVISION=...`) sem acessar USB.

## Estrutura do projeto

```text
.
├── src/
│   ├── app/              # Sessão desktop, tema e instância única
│   ├── core/             # Modelo de configurações, perfis, persistência e integração
│   ├── hardware/         # Descoberta, transporte USB, protocolo e controlador
│   ├── ui/               # Janela principal, páginas e widgets desenhados sob medida
│   ├── cli/              # Utilitário headless de configurações
│   └── main.cpp          # Ponto de entrada da interface gráfica
├── tests/                # Testes unitários, de interface e de hardware físico
├── docs/                 # Arquitetura, procedência, arte e capturas de tela
├── assets/               # Recursos do Qt
├── packaging/            # Entrada de desktop e ícone
├── CMakeLists.txt
├── CONTRIBUTING.md
├── CHANGELOG.md
├── CODE_OF_CONDUCT.md
├── SECURITY.md
├── LICENSE
├── README.md
└── README.pt-BR.md
```

## Testes

O projeto inclui testes automatizados que não exigem hardware, além de uma sonda de hardware opcional (opt-in).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

- `r1.protocol` verifica a codificação dos relatórios, os 310 valores distintos de DPI, bateria, ACKs, leitura de retorno e caminhos de erro.
- `r1.settings` valida limites, perfis, persistência via QSettings e integração de autostart.
- `r1.authorization` roda sem o gate global de hardware e usa um resolvedor de dispositivos e um transporte USB simulados para provar que dispositivos externos ou de produto desconhecido nunca chegam a `libusb_open()`, `libusb_claim_interface()` nem ao transporte: os caminhos de Apply, bateria, leitura e sessão direta os recusam de forma determinística, sem dispositivo físico e sem nenhum caso ignorado. `r1.isolation` verifica separadamente que o gate `R1_TEST_DISABLE_HARDWARE=1` bloqueia descoberta, resolução e transporte mesmo com costuras simuladas instaladas.
- `r1.ui` exercita a interface Qt offscreen, incluindo controles, configurações em etapas, o contrato de persistência do Apply (só um apply confirmado é salvo), bloqueio dos editores durante Apply assíncrono e preservação de edições feitas durante a operação, seleção de estágio sem alegar escrita, **Show All** apenas como inspeção, **Read from mouse**, razões de contraste, fallback de fonte, atalhos, encerramento adiado e invariantes de layout responsivo.
- `r1.hardware.probe` usa os backends reais libudev/libusb e é **opt-in** (`-DR1_ENABLE_HARDWARE_TESTS=ON`): exige um mouse Attack Shark físico e um `ctest` comum nem o compila.

Para exercitar manualmente o caminho real de escrita:

```sh
cmake -B build-hw -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DR1_ENABLE_HARDWARE_TESTS=ON
cmake --build build-hw -j$(nproc)
./build-hw/tests/r1_hardware_probe --apply
```

Isso aplica as configurações salvas ao dispositivo detectado. `--apply` só retorna sucesso quando cada escrita é confirmada por ACK e a leitura de retorno do firmware via Relatório `0xA0` corresponde às configurações salvas. A sonda não simula comunicação USB; testes de protocolo operam apenas sobre buffers de bytes e não representam uma sessão de hardware. O gancho de teste de rollback também é habilitado por `-DR1_ENABLE_FAULT_INJECTION=ON` e é recusado no configure para builds Release.

## Estado atual do desenvolvimento

**Pré-release / desenvolvimento inicial.** A versão atual é [`v0.1.0-alpha.2`](https://github.com/kassio-lab/Attack-Shark-R1-Unofficial/releases/tag/v0.1.0-alpha.2), o segundo pré-release público da implementação independente. Interfaces, tratamento de protocolo e comportamentos ainda podem mudar antes da 1.0. As alterações são registradas em [CHANGELOG.md](CHANGELOG.md).

## Limitações conhecidas

- Os perfis podem ser aplicados, mas ainda não podem ser salvos, carregados ou editados.
- O suporte a macros não está implementado.
- O modo com fio `1d57:fa61` passou nos testes físicos de Apply, leitura e restauração usando consultas de DPI/configuração de 52/13 bytes (16 alterações e 16 restaurações na sessão de 22/12/2026). O `fa55` legado continua sem teste físico.
- A ausência de resposta pode indicar repouso ou perda de sinal. O receptor já foi observado no nível 10/10 (100%) e no nível 9/10 (90%, quadro `03 10 40 01 09`, indicação de carga desligada) após dias de uso. Estado de carregamento, limites intermediários de descarga, curva de bateria e autonomia total continuam desconhecidos, sem estimativas. A última leitura recebe horário e o cache legado `lastBatteryPercent` nunca aparece como leitura atual.
- As taxas de polling foram medidas apenas no receptor 2.4 GHz `1d57:fa60` testado; medições curtas via HID foram coerentes com as quatro configurações (cerca de 1001/501/251/126 relatórios/s em uma execução, e 949,3 relatórios/s a 1000 Hz em outra captura parcial). 1000 Hz sustentado e outras unidades/variações permanecem não verificados.
- A sensibilidade absoluta de DPI/CPI não foi calibrada por deslocamento físico medido; o valor verificado é a configuração codificada nos relatórios e lida de volta do firmware.
- O efeito específico de suavização do Ripple Control não foi isolado do Angle Snap, e latência de clique, Key Response e efeitos dos filtros no modo com fio não foram medidos independentemente.
- O efeito visível do temporizador de suspensão não foi verificado (a unidade de teste não mostrou mudança observável antes da suspensão profunda); intervalos de suspensão profunda acima de 40 minutos, transições de carregamento e o momento exato de entrada/suspensão continuam parciais.
- O modo de iluminação armazenado não tem efeito visível na unidade R1 testada (sem LED endereçável); o comportamento de iluminação em unidades da família X11 não foi verificado.
- Uma desconexão do receptor foi observada após escrita de 12100 DPI; os relatórios receberam ACK, mas a verificação falhou e o rollback retornou falha, depois do que o receptor reenumerou. A causa é desconhecida. O rollback é testado com injeção de falhas e falhas simuladas; uma falha física espontânea de rollback não foi induzida.
- Bytes do Relatório `0x05` sem semântica documentada (incluindo bytes 6..8 e os nibbles baixos de alguns campos) são preservados a partir do snapshot bruto e cobertos por testes unitários com as capturas documentadas, mas sua equivalência leitura/escrita não foi revalidada em hardware físico nesta revisão.
- A interface do aplicativo está disponível apenas em inglês no momento.
- Ainda não há pacotes de distribuição (AUR, `.deb` etc.); o repositório inclui uma regra udev para acesso USB.
- O projeto tem como alvo o Attack Shark R1. Alguns caminhos de protocolo também reconhecem quadros de bateria do X11/X6 e o ID com fio mais antigo, mas esses dispositivos não são o alvo principal e podem apresentar diferenças não testadas.
- A CI compila e executa os testes no Ubuntu; os testes de hardware continuam locais e são opt-in. Consulte [`.github/workflows/build.yml`](.github/workflows/build.yml).
- A licença MIT cobre o código-fonte, a documentação e a arte original deste repositório. Consulte [docs/PROVENANCE.md](docs/PROVENANCE.md) para a auditoria de procedência.

## Roadmap

- Adicionar salvamento, carregamento e edição de perfis personalizados.
- Avaliar suporte a macros dentro dos limites do protocolo documentado.
- Fornecer empacotamento para distribuições populares (Arch/AUR, Debian, Fedora).
- Ampliar a cobertura de hardware validado em modelos compatíveis da Attack Shark.

Os itens do roadmap são intenções, não compromissos nem funcionalidades atuais.

## Como contribuir

Contribuições, relatos de bugs e testes em hardware são bem-vindos. Leia [CONTRIBUTING.md](CONTRIBUTING.md) antes de abrir uma issue ou pull request e siga o [Código de Conduta](CODE_OF_CONDUCT.md).

Para problemas de segurança, siga [SECURITY.md](SECURITY.md) em vez de abrir uma issue pública.

## Créditos e referências

- O comportamento do protocolo foi verificado com referências públicas de engenharia reversa:
  - [4mrco/attack-shark-r1-rs](https://github.com/4mrco/attack-shark-r1-rs)
  - [HarukaYamamoto0/attack-shark-x11-driver](https://github.com/HarukaYamamoto0/attack-shark-x11-driver/)
- A procedência arquivo por arquivo está em [docs/PROVENANCE.md](docs/PROVENANCE.md), e o histórico independente é explicado em [docs/HISTORY.md](docs/HISTORY.md).
- O que foi verificado em hardware físico, e o que continua pendente, está em [docs/HARDWARE-VALIDATION.md](docs/HARDWARE-VALIDATION.md).
- Arte principal dos READMEs gerada com Gemini e fornecida pelo mantenedor do projeto.
- Os ícones atuais da interface são desenhados diretamente em `src/ui/widgets.cpp`.
- Toda a arte incluída é original deste projeto; consulte a auditoria de procedência para detalhes.

## Licença

O código-fonte, a documentação e os assets de imagem deste repositório são distribuídos sob a [Licença MIT](LICENSE).

A licença MIT não reivindica a propriedade de bibliotecas de terceiros (Qt, libudev, libusb) nem de fatos de protocolo referenciados para interoperabilidade de hardware. Consulte [NOTICE](NOTICE) para o escopo exato, marcas e notas sobre pesquisa de terceiros.
