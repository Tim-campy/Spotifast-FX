# CLAUDE.md

Projeto: **Spotifast FX** (nome provisório), um fork do
[Spotifast](https://github.com/crmne/spotifast) para Windows que embute a rota
de áudio do [FxSound](https://github.com/fxsound2/fxsound-app).

Objetivo: no modo **Spotify Soloist**, o **equalizador, o balanço e o
mono/stereo** do miniplayer passam a funcionar de forma audível, e o usuário
instala tudo com **um único instalador**, que põe o programa e o driver de
áudio virtual ao mesmo tempo. Ninguém precisa instalar o Spotifast oficial nem
o aplicativo FxSound.

Responda e escreva relatórios em português. Código, comentários e mensagens de
commit em inglês, como no upstream.

Leia também `AGENTS.md` e `CONTRIBUTING.md` do Spotifast. Eles continuam
valendo para o código herdado, exceto onde este arquivo diz o contrário.

## Estado verificado do código

Analisado no Spotifast 0.18.0 (commit `8ded37c`) e no FxSound (commit
`576eb5d`). Confira de novo antes de confiar: os dois projetos mudam rápido.

### Por que não funciona hoje

- O DSP já existe no Spotifast: `src/eq.rs` (`Processor::apply`) faz EQ de dez
  bandas, preamp, balanço (`channel_gains`) e mono. O miniplayer emite
  `Action::SetBalance`, `Action::ToggleMono` e as ações do EQ
  (`src/ui/winamp/mod.rs`, `src/ui/winamp/equalizer.rs`).
- No player embutido (librespot, `src/player.rs` + `src/sink.rs`) tudo
  funciona porque o Spotifast é dono do PCM.
- No Soloist o áudio sai de outro processo (`soloist.exe`), e cada sistema tem
  sua rota em `src/soloist/audio.rs` e `src/soloist/native.rs`:
  - Linux (PipeWire) e macOS (`native/macos.mm`): EQ audível.
  - **Windows: `native/windows.cpp` só observa.** Captura o processo por
    WASAPI process loopback para os visualizadores. Em `native.rs`,
    `Audio::new(..., cfg!(target_os = "macos"))` deixa `process_output` falso,
    então `eq.process` nem é chamado e nada é tocado de volta.
- Motivo, em `docs/_reference/soloist.md` ("Native audio"): os controles de
  sessão do WASAPI afetam a captura junto, então não há como calar a saída
  direta do Soloist sem calar o que se captura.

Falta um **destino silencioso** para o Soloist e uma **saída própria**.

### O que vem do FxSound

- **Driver virtual `fxvad`**, versão 14.1.0.0, que cria o endpoint
  "FxSound Speakers" (dispositivo "FxSound Audio Enhancer", constantes em
  `audiopassthru/include/sndDevices.h`). Não há código-fonte do driver: só
  binários assinados em `Installer/Drivers/Version14/win10/{x64,x86,arm64}/`
  (`fxvad.inf`, `fxvad.sys`, `.cat` e `fxdevcon64.exe`).
- **Instalação do driver**: `Installer/DfxInstall/DfxInstall/DfxInstall.cpp`
  roda `fxdevcon install "<caminho>\fxvad.inf"` e, para remover,
  `fxdevcon remove *DFX12`. O fonte do `fxdevcon` está em
  `Installer/DfxInstall/fxdevcon/`. **Corrigido em 2026-12-18:** o ID de
  hardware da versão 14 é `Root\FXVAD`; `fxdevcon64 remove root\fxvad` falha
  no x64. O instalador do fork instala com
  `fxdevcon64 install fxvad.inf root\fxvad` e remove com
  `pnputil /delete-driver oemNN.inf /uninstall` mais `DiUninstallDevice` nos
  nós que sobram (`packaging/windows/fx-driver.c`).
- **`audiopassthru/`**: captura o loopback do endpoint virtual e toca no
  dispositivo real (`src/sndDevices/sndDevicesDoCapture.cpp`,
  `sndDevicesDoPlayback.cpp`), com troca de dispositivo e callbacks de volume.
  É a referência principal para a rota.
- **`dsp/` (DfxDsp)**: não usar. O EQ do miniplayer é o de `src/eq.rs`.

### Como o Spotifast é empacotado no Windows

- Pacote MSI feito com WiX 5: `packaging/windows/spotifast.wxs` e
  `packaging/windows/build-msi.py` (detalhes em `PACKAGING.md`). O
  `spotifast.iss` (Inno Setup) é legado.
- O MSI instala **por usuário, sem elevação**, em
  `%LOCALAPPDATA%\Programs\Spotifast`, com `UpgradeCode` fixo.
- O atualizador (`src/updates.rs`, fastframe-update) baixa versões do upstream
  e roda `msiexec /qn` sem elevação.

Isso conflita com o driver, que exige administrador. Ver "Instalador".

## Estado (2026-12-18)

Fases 1 a 9 feitas; publicado o release `v0.18.0-fx.1` em
https://github.com/Tim-campy/Spotifast-FX (fork público do upstream, GitHub
Actions desligado; remoto `origin`, upstream em `upstream`). Evidências em
`docs/fx-route/experiments.md`; visão geral em `docs/fx-route/README.md`.

Decisões do usuário:
- Rota por preferência de saída por aplicativo, mantida entre execuções
  (opção A, ver Regras). O dispositivo padrão nunca muda.
- Instalador MSI **por máquina** (`packaging/windows/spotifast-fx.wxs`), em
  `Program Files\Spotifast FX`, com o driver, num só UAC.
- Release **com MilkDrop**. Versão `0.18.0-fx.N` (MSI compara `0.18.0` e
  aceita atualização de mesma versão).
- Atualizador desligado (`updates::SELF_UPDATE = false`).
- Nome "Spotifast FX" em tudo que o usuário vê, por `crate::i18n` (os
  catálogos continuam os do upstream) e textos fixos; a linha de fork do
  "Sobre" está traduzida em `i18n::fork_notice`.
- Correções fora do áudio aceitas: EQ sem estalos em `eq.rs` (vale para o
  player embutido) e retomada da música quando o Soloist recusa o contexto.
- Licença AGPL-3.0-or-later do fork, MIT do Spotifast em `LICENSE-MIT`.

Não testado ainda: FxSound oficial instalado ou aberto junto (H4),
convivência com o MSI oficial do Spotifast, usuário comum com senha de
administrador, mudança de taxa de amostragem.

Build do release: ver o README ("Build from source"). Nesta máquina o
gerador do CMake tem de ser Ninja (`CMAKE_GENERATOR=Ninja` num prompt
vcvars64): o gerador multiconfiguração do Visual Studio misturou objetos do
CRT de debug no libprojectM.

## Arquitetura alvo

```
soloist.exe ──► endpoint virtual fxvad (silencioso)
                      │ captura (process loopback ou loopback do endpoint)
                      ▼
   eq::Processor (EQ, preamp, balanço, mono) ─► AudioTap (visualizadores)
                      ▼
              limiter ─► volume ─► WASAPI render no dispositivo real
```

O modelo a seguir é o do macOS, que já existe: `process()` altera o buffer no
lugar e o adaptador nativo toca o resultado; o volume da fonte fica em 100% e
o fader passa a ser o `OutputVolume`. No Windows:

1. `native/windows.cpp` ganha um `IAudioRenderClient` no dispositivo real, com
   fila entre captura e saída.
2. `process_output` deixa de ser `cfg!(target_os = "macos")` e passa a ser
   verdadeiro no Windows **somente quando a rota está de fato montada**.
3. O atraso da fila é informado em `delay_ms` (`State`), como nas outras
   rotas, para a posição e as letras continuarem sincronizadas.
4. Os visualizadores ficam pós-EQ e pré-volume, como exige o `AGENTS.md`.

## Instalador

Um instalador, uma execução, um pedido de administrador.

- **Driver junto com o programa.** Empacote os arquivos de
  `Installer/Drivers/Version14/win10/<arquitetura>/` sem modificá-los:
  qualquer alteração no `.inf` ou no `.sys` invalida a assinatura.
- **Elevação.** O driver precisa de administrador e o MSI atual é por usuário.
  Decida entre (a) bootstrapper elevado que instala o driver e depois chama o
  MSI por usuário, ou (b) pacote por máquina com ação personalizada elevada.
  Apresente as duas opções ao usuário com os prós e contras antes de
  implementar.
- **Driver já presente.** Se o `fxvad` já estiver instalado (por exemplo pelo
  FxSound oficial), não reinstale por cima nem rebaixe a versão.
- **Desinstalação.** Remove o driver somente se foi este instalador que o
  instalou e o FxSound oficial não está instalado. Registre essa informação na
  instalação.
- **Falha do driver não aborta a instalação.** O programa instala e funciona
  sem EQ no Soloist, com aviso claro.
- **Identidade própria.** Nome do produto, `UpgradeCode`, pasta de instalação
  e pastas de configuração (`src/paths.rs`) diferentes das do Spotifast
  oficial, para os dois poderem coexistir e um não sobrescrever o outro. O
  nome e o "Sobre" deixam claro que é um fork não oficial.
- **Atualizador.** Desligue ou redirecione `src/updates.rs`: do jeito que
  está, ele substituiria o fork pela versão oficial. Atualizações do fork não
  reinstalam o driver se a versão não mudou.
- O instalador não será assinado. O aviso do SmartScreen é esperado;
  documente-o nas instruções.

## Hipóteses a validar antes de implementar

Nada abaixo foi testado. Cada item vira um experimento pequeno e isolado
(em `examples/` ou num teste `#[ignore]`), com resultado em
`docs/fx-route/experiments.md`, inclusive os que falharem.

- **H1. Dá para mandar só o `soloist.exe` para o endpoint fxvad.** Caminhos,
  em ordem de preferência: (a) opção de dispositivo do próprio Soloist (no
  Linux existe `--pipewire-device`; rode `soloist.exe --help`); (b) roteamento
  por aplicativo do Windows, via `IAudioPolicyConfig`, que não é documentada e
  muda entre builds do Windows; (c) tornar o fxvad o dispositivo padrão do
  sistema enquanto o programa roda, como o FxSound faz. O caminho (c) afeta
  todos os programas e só entra com aprovação explícita do usuário.
- **H2. O process loopback atual continua capturando o Soloist quando ele toca
  num endpoint que não é o padrão.** Se não, use loopback do endpoint virtual,
  como o `audiopassthru`.
- **H3. O driver instala e carrega no Windows 11 atual** só com
  `fxdevcon install fxvad.inf`, com Secure Boot e integridade de memória
  ligados. O driver é de 2021; confirme a assinatura do `.cat`.
- **H4. Com o app FxSound aberto ao mesmo tempo, o áudio toca duas vezes**
  (ele também captura o endpoint virtual). Definir detecção e comportamento.
- **H5. Se o dispositivo padrão do usuário já for o fxvad,** a saída precisa
  escolher o dispositivo real, senão fecha um laço de realimentação.
- **H6. Latência e drift** entre os relógios de captura e de saída. Medir e
  ver como o `audiopassthru` trata o acúmulo na fila.

Se H1 ou H3 falharem em todos os caminhos aceitáveis, pare e relate. Não
troque de abordagem por conta própria.

## Fases

1. **Preparação.** Fork compilando no Windows sem alterações; reproduzir o
   defeito. Ler `src/soloist/` inteiro, `audiopassthru/src/sndDevices/` e
   `Installer/DfxInstall/` antes de escrever código.
2. **Experimentos H1 a H6.** Para esta fase o driver pode ser instalado à mão.
3. **Saída própria.** Render no dispositivo real, ainda sem DSP: o som sai
   idêntico, uma vez só, sem estalos.
4. **DSP ligado.** EQ, preamp, balanço e mono audíveis; visualizadores certos.
5. **Volume.** Modelo do macOS (fonte em 100%, `OutputVolume` como fader),
   incluindo volume alterado pelo celular.
6. **Robustez.** Troca e remoção de dispositivo, mudança de taxa de
   amostragem, reinício do Soloist, suspensão do PC, driver ausente, FxSound
   aberto. Usar o mecanismo de reparo que já existe (`Repairs` em `audio.rs`).
7. **Identidade e atualizador.** Renomear, separar pastas, tratar
   `src/updates.rs`.
8. **Instalador único.** Programa + driver, desinstalação, atualização.
9. **Documentação.** Instruções de uso, `NOTICE.md`,
   `docs/_reference/soloist.md`.

Uma fase só começa quando a anterior atende aos critérios de aceite dela.

## Regras

- **Falha nunca pode deixar o usuário sem som.** Se a rota não montar, o
  Soloist continua na saída normal, sem EQ. Qualquer roteamento persistente
  feito no Windows é restaurado ao encerrar e na próxima abertura depois de um
  crash, com uma exceção decidida pelo usuário em 2026-12-18 (opção A):
  - A preferência por aplicativo que manda o `soloist.exe` **da pasta
    privada do fork** para o fxvad fica gravada entre execuções. O Soloist
    nunca reabre o fluxo, e o Windows guarda a preferência pelo caminho do
    executável (ver `docs/fx-route/experiments.md`, H1(b)). Mantê-la evita um
    reinício do player a cada abertura.
  - O dispositivo padrão do sistema nunca muda, e nenhum outro programa é
    redirecionado.
  - Se a rota não montar, o fork limpa a preferência e reinicia o Soloist na
    saída normal. O desinstalador remove a preferência.
- **Não mexa no sistema sem pedir.** Durante o desenvolvimento, não instale
  nem remova drivers, não mude o dispositivo padrão e não altere volume de
  endpoint ou de outras sessões sem aprovação explícita do usuário nesta
  conversa. Instalar driver exige administrador e pode afetar o áudio do PC
  inteiro: peça antes, diga o que vai rodar e como desfazer.
- **Licença.** O usuário aceitou as consequências: código do FxSound pode ser
  copiado, portado ou linkado, e o projeto é distribuído sob **AGPL-3.0**.
  Troque o `LICENSE`, mantenha os avisos de copyright dos arquivos de origem e
  registre em `NOTICE.md` o que veio de cada projeto (o código do Spotifast
  continua MIT, com o aviso original preservado).
- **Não abra PR nem issue** no Spotifast ou no FxSound. O Spotifast declara
  que não instala driver virtual; este fork contraria isso de propósito.
- **Só o Windows muda no áudio.** Tudo novo fica atrás de
  `cfg(target_os = "windows")` e da feature `soloist-native-audio`. Linux e
  macOS continuam compilando. O player embutido não é tocado.
- **Tempo real.** No caminho de áudio: sem alocação, sem lock bloqueante, sem
  log, sem I/O. Siga o contrato de `native/audio.h`: só `control()` roda em
  callback; `process()` e `event()` rodam no worker dedicado.
- **Um DSP só.** `crate::eq::Processor` e `crate::limiter::Limiter`.
- **Sem configurações novas** a menos que o usuário peça.
- **Nada de contornar DRM**, gravar áudio em disco ou capturar o mix do
  sistema. Só o `soloist.exe` iniciado pelo próprio programa.
- Sem refatorações fora do escopo. Diffs pequenos, um assunto por commit, para
  facilitar trazer atualizações do upstream.

## Ambiente

- Windows 11 ou build 20348 em diante, x86_64. Soloist exige Spotify Premium.
- Rust fixado em `rust-toolchain.toml` (1.98.0), MSVC para o `cc` compilar
  `native/windows.cpp` (ver `build.rs`, `native_soloist_audio`) e WiX 5 para o
  instalador.
- O PC de desenvolvimento tem 8 GB de RAM: use `cargo build -j 2`, evite
  `--all-features` junto com outras tarefas pesadas e não rode mais de um
  build ao mesmo tempo.
- Clone o FxSound fora da árvore do fork (por exemplo `../fxsound-app`) para
  consulta. Os binários do driver entram no repositório em
  `packaging/windows/driver/`, copiados sem alteração, com a origem e o commit
  anotados.

## Validação

Antes de cada commit:

```
cargo fmt --all --check
cargo clippy --locked --all-targets -- -D warnings
cargo test --locked --all-targets
```

Teste novo acompanha comportamento novo. O modelo para áudio é
`src/soloist/native/windows_test.rs`; para o instalador,
`packaging/windows/test-msi.py` e `test-uninstall.py`. A lógica de
`Audio::process` é testável sem dispositivo de áudio.

O que depende de ouvir, ou de instalar em máquina limpa, vai para um roteiro
em `docs/fx-route/manual-test.md`. Diga com clareza o que foi verificado por
teste e o que depende do usuário. Nunca declare que "funciona" sem uma das
duas coisas.

## Critérios de aceite

Áudio, com Soloist e o miniplayer aberto:

- Mover uma banda do EQ ou o preamp muda o som em tempo real.
- Balanço todo à esquerda silencia o canal direito, e vice-versa.
- MONO deixa os dois canais idênticos; STEREO desfaz.
- O áudio toca uma única vez, sem eco, estalos ou drift após 30 minutos.
- Volume a zero silencia e os visualizadores continuam se movendo.
- Com a rota falhando ou o driver ausente, o Soloist toca normalmente.
- Fechar o programa, mesmo pelo Gerenciador de Tarefas, não deixa nenhum
  programa preso ao endpoint virtual.
- Player embutido sem mudança de comportamento.

Instalador, em um Windows sem Spotifast e sem FxSound:

- Um único arquivo instala programa e driver com um só pedido de
  administrador, e o EQ no Soloist funciona na primeira execução.
- Desinstalar remove o programa e o driver, e o áudio do sistema volta ao
  dispositivo que era o padrão antes.
- Em uma máquina que já tem o FxSound oficial, instalar e desinstalar este
  programa não quebra o FxSound.
- Convive com o Spotifast oficial instalado, sem compartilhar pastas.
- O atualizador não substitui o fork pela versão oficial.

## Relato

Ao fim de cada sessão: o que foi feito, hipóteses confirmadas e refutadas com
a evidência, o que não foi medido (escreva `UNKNOWN`, não estime), bloqueios e
o próximo passo recomendado.
