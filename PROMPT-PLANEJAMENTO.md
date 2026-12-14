# 🎮 Planejamento — SOCOM: U.S. Navy SEALs — Fireteam Bravo (2005) para PC

## 📂 0. Contrato obrigatório do workspace local

O usuário já possui três pastas irmãs: `PSPRecomp/`, `iso/` e a pasta de distribuições. Na captura fornecida, esta última se chama **`dists/`**; no texto, foi chamada de **DIST**. Use `dists/` como padrão correspondente à captura, sem renomear nenhuma pasta.

Este contrato substitui a orientação anterior de iniciar a sessão dentro de `PSPRecomp/`. Inicie o Claude Code na **pasta pai comum**, denominada `<WORKSPACE_ROOT>`, e mantenha o kit como subpasta existente. Os requisitos funcionais do planejamento anterior continuam válidos.

### 🧭 0.1. Resolução dos caminhos

| Nome lógico | Local planejado | Uso |
| --- | --- | --- |
| `WORKSPACE_ROOT` | Pasta pai das três pastas | Raiz da sessão e dos documentos de orientação |
| `KIT_ROOT` | `<WORKSPACE_ROOT>/PSPRecomp` | Checkout local a auditar e reutilizar |
| `ISO_ROOT` | `<WORKSPACE_ROOT>/iso` | Leitura da ISO original |
| `DIST_ROOT` | `<WORKSPACE_ROOT>/dists` | Uma pasta por versão empacotada |
| `PROFILE_ROOT` | `<KIT_ROOT>/profiles/socom_ftb` | Código, specs e configuração específicos |
| `BUILD_ROOT` | `<KIT_ROOT>/out` | Builds, caches e staging temporário |
| `GAME_WORK_ROOT` | `<PROFILE_ROOT>/game/<variant_id>` | Insumos preparados da variante; locais e ignorados |

Esses nomes são conceitos desta especificação, **não variáveis, flags ou APIs já implementadas pelo PSPRecomp**. Não invente comandos para usá-los.

Confirme os nomes no filesystem antes de qualquer escrita. Se apenas `DIST/` existir no lugar de `dists/`, adote esse caminho existente e registre a escolha. Se as duas existirem e não houver configuração explícita, não escolha silenciosamente: bloqueie somente a publicação até resolver a ambiguidade. Não crie uma segunda pasta de distribuição nem renomeie a existente por conveniência.

Descubra a raiz a partir do workspace configurado, não de uma letra de unidade presumida. Comandos futuros devem usar caminhos resolvidos e corretamente delimitados, inclusive com espaços e acentos. Identifique Windows nativo ou WSL e não misture suas representações de caminho. O funcionamento não deve depender do diretório corrente do terminal.

### 🌳 0.2. Estrutura geral

Apenas as três pastas informadas pelo usuário são conhecidas. Os demais itens abaixo são destinos propostos, não arquivos cuja existência foi verificada. Não crie pastas de releases ou executáveis vazios durante o planejamento.

```text
<WORKSPACE_ROOT>/
├── CLAUDE.md                          # Diretrizes deste workspace
├── PROMPT-PLANEJAMENTO.md              # Especificação completa
├── ESTRUTURA-LOCAL.md                  # Contrato de pastas e versões
├── PSPRecomp/                         # Kit LOCAL existente; código e builds
│   ├── ...                            # Preservar o checkout existente
│   ├── profiles/socom_ftb/            # Perfil proposto para o jogo
│   │   ├── docs/                      # Specs, ADRs, backlog e testes planejados
│   │   ├── host/                      # Integração específica do jogo
│   │   ├── config/                    # Configuração versionável, sem dados privados
│   │   ├── game/<variant_id>/         # Insumos preparados locais; fora do Git
│   │   ├── generated/                 # C++ AOT local; inicialmente fora do Git
│   │   └── analysis/                  # Análises privadas; fora do Git
│   └── out/                           # Intermediários; fora do Git
│       ├── build/                     # Configurações/targets de compilação
│       └── staging/                   # Preparação e validação dos pacotes
├── iso/                               # ISO original; somente leitura
│   └── <arquivo-real-do-jogo>.iso      # Nome a descobrir; não renomear
└── dists/                             # A pasta de distribuição informada
    ├── v0.1.0-alpha.1/                 # Exemplo de versão futura
    ├── v0.1.0-alpha.2/                 # Outra versão; não sobrescreve a anterior
    └── v0.1.0/                        # Exemplo; não implica release aprovado
```

`<arquivo-real-do-jogo>` e `<variant_id>` são placeholders. Não os transforme literalmente em nomes de arquivo. A estrutura interna do perfil e do build deve ser ajustada ao checkout real, mantendo obrigatoriamente a separação entre as três pastas principais.

### 🔒 0.3. Limites de cada pasta

**`PSPRecomp/` — kit e desenvolvimento.** Reutilize o checkout local. Não clone outro kit, não crie `PSPRecomp/PSPRecomp`, não faça pull/reset/clean nem troque a branch automaticamente. Registre o estado e preserve modificações existentes. Execute comandos de build com a raiz correta do kit, mesmo iniciando a sessão no workspace pai. Mantenha as specs do port em `profiles/socom_ftb/docs/`, sem substituir a documentação upstream.

**`iso/` — fonte original imutável.** Permita inventário, leitura de metadados e cálculo de hashes em ferramentas locais. Não altere, remova, renomeie, sobrescreva ou extraia arquivos dentro desta pasta. Se houver mais de uma ISO, apresente as candidatas e selecione a variante por configuração explícita, não pelo primeiro nome encontrado. Não assuma que a mera presença da ISO fornece um executável pronto para AOT. Quando a preparação for autorizada, os derivados ficam em `GAME_WORK_ROOT`, sem modificar a fonte.

**`dists/` — histórico de versões.** Não usar como diretório de compilação, extração, caches ou logs de desenvolvimento. Toda versão empacotada fica em uma subpasta própria. Não criar uma pasta concorrente `dist/`, `DIST/` ou `PSPRecomp/dists/`. Uma publicação local não implica autorização de redistribuição pública.

Verifique os limites reais dos repositórios Git. Um ignore dentro de `PSPRecomp/` não substitui uma política para as pastas irmãs. Não inicialize um repositório na raiz automaticamente. Caso a raiz também seja versionada, planeje ignorar `iso/` e o `DIST_ROOT` efetivo nela; dentro do kit, ignore os derivados privados e os intermediários nos caminhos corretos. Não sobrescreva regras existentes nem remova arquivos já rastreados sem autorização.

### 📦 0.4. Uma distribuição por versão

Use o formato proposto `dists/v<major>.<minor>.<patch>[-<prerelease>]/`. Exemplos ilustrativos: `v0.1.0-alpha.1`, `v0.1.0-alpha.2` e `v0.1.0`. A versão e o estado de maturidade devem ser definidos pelos resultados, não inferidos desses exemplos.

Não sobrescreva uma versão publicada. Se a pasta de destino existir, interrompa a publicação e exija outra versão. Mantenha versões anteriores; a remoção de um release depende de uma solicitação explícita e específica.

Estrutura de pacote proposta:

```text
dists/v0.1.0-alpha.1/
├── app/
│   ├── socom-ftb.exe                  # Nome de saída proposto, não target existente
│   ├── <dependencias-de-runtime>     # Somente dependências permitidas
│   ├── defaults/                     # Padrões de vídeo, input e HUD
│   └── licenses/                     # Avisos e licenças aplicáveis
├── README.md                         # Instruções e limitações desta versão
├── CHANGELOG.md                      # Alterações reais
├── build-manifest.json               # Proveniência, variante e recursos validados
├── validation-report.md              # Testes efetivamente executados
└── checksums.sha256                  # Integridade dos arquivos do pacote
```

Planeje o fluxo **compilar em `BUILD_ROOT` → preparar em `BUILD_ROOT/staging` → validar → promover para `DIST_ROOT/<versão>`**. Não publique uma pasta incompleta nem destrua releases anteriores quando um build falhar. A promoção deve ser sem sobrescrita, com controle de concorrência e estratégia segura para o filesystem utilizado; não presuma atomicidade entre volumes diferentes.

O manifesto deve registrar versão, data UTC, commits efetivos, estado de modificações locais e sua identificação quando aplicável, toolchain, dependências, plataforma, variante e hashes, configuração do build, recursos realmente presentes, testes executados e limitações. Não registrar caminhos pessoais absolutos ou conteúdo do jogo no manifesto distribuível. Calcule checksums depois de finalizar o pacote, excluindo o próprio arquivo de checksums.

Uma build experimental pode ser arquivada com esse rótulo e testes apropriados ao marco atingido; não pode ser apresentada como campanha completa, 60 FPS validado ou release final sem evidência. Os gates continuam obrigatórios.

Não copiar a ISO, o conteúdo comercial extraído, saves, dumps, corpus AOT ou diretórios privados por meio de um empacotamento indiscriminado do workspace. Use uma lista explícita de saídas permitidas. A autorização de incluir o binário nativo ou gerador continua sujeita à revisão de proveniência prevista no plano original.

### 💾 0.5. Dados do jogador e independência entre versões

Não gravar saves, preferências, logs, cache ou mods do jogador dentro dos pacotes imutáveis em `dists/<versão>/`. Padrão proposto para o host Windows: `%LOCALAPPDATA%/SOCOM-FTB/`, com separação por variante e schema quando necessário. Confirmar a política em ADR antes da implementação.

Preserve preferências de vídeo/input, toggles da HUD, packs externos e saves ao atualizar a versão. Faça backup antes de migrações e impeça que uma versão antiga corrompa um schema novo. Mods incompatíveis devem ser desativados com diagnóstico, não aplicados silenciosamente.

Descubra os dados originais por uma configuração local resolvida, sem embutir o caminho absoluto do desenvolvedor no executável. Testar executar a build a partir de sua pasta de versão ou de um atalho, sem depender do diretório corrente. Isso não elimina a necessidade de insumos locais nem pressupõe que leitura direta da ISO já exista no kit.

### ✅ 0.6. Critérios de aceite deste contrato

- Workspace, kit, ISO e destino descobertos; ambiguidades registradas sem mudanças destrutivas.
- Kit local reutilizado e original da ISO preservado; hashes comparáveis antes/depois das etapas que consumirem o arquivo.
- Builds e staging fora de `dists/`; uma pasta exclusiva para cada versão publicada.
- Segunda versão publicada sem modificar a primeira; tentativa de republicar a mesma versão recusada.
- Falha de build/publicação não altera releases anteriores nem deixa um pacote incompleto marcado como pronto.
- Configurações, saves e mods preservados entre versões; incompatibilidades de schema tratadas explicitamente.
- Pacote verificado por lista de arquivos permitidos, checksums e ausência de dados comerciais copiados indevidamente.
- Nenhum teste descrito acima marcado como executado nesta sessão apenas por constar no planejamento.

Durante a sessão atual, planeje essas regras e grave somente documentação quando autorizado. Não criar builds, extrair a ISO, publicar releases, editar configuração de permissões ou fazer limpeza automática em nome deste contrato.

## 🧭 1. Sua função e o resultado desta sessão

Atue como arquiteto de recompilação estática, engenheiro de runtime e líder técnico de um port não oficial para PC.

Planeje uma recompilação estática do jogo original de PSP SOCOM: U.S. Navy SEALs — Fireteam Bravo, lançado em 2005. Não confunda com Fireteam Bravo 2, Fireteam Bravo 3 ou jogos de SOCOM para PS2.

Kit obrigatório:
https://github.com/jessicanataliagta/PSPRecomp

Ferramenta de desenvolvimento: Claude Code.

Raiz da sessão: `<WORKSPACE_ROOT>`, a pasta pai de `PSPRecomp/`, `iso/` e `dists/`. Kit a utilizar: `<WORKSPACE_ROOT>/PSPRecomp`, já existente; não fazer um clone novo.

Esta sessão é de investigação e planejamento, não de implementação completa. Analise o repositório, proponha a arquitetura e produza especificações executáveis por etapas. Não programe o port, não modifique o core e não gere grandes volumes de código antes da aprovação do plano.

Se estiver em Plan Mode, apresente o plano sem tentar gravar arquivos fora das permissões desse modo. Em uma sessão com escrita autorizada, grave apenas a documentação de planejamento. Preserve arquivos e alterações existentes.

Não interrompa a elaboração do plano por informações ausentes: registre hipóteses e bloqueios, planeje as investigações e continue com o que pode ser estabelecido. Só bloqueie os marcos que realmente dependam dessas informações.

## 🎯 2. Objetivos do produto

O resultado pretendido é executar a lógica original do jogo como código nativo recompilado para PC, preservando campanha, regras, missões, IA, áudio, animações, progressão e comportamento de save/load.

Plataforma inicial proposta: Windows 11 x64. Justifique qualquer alteração; outras plataformas ficam fora da primeira entrega.

Recursos obrigatórios:
- Renderização em resoluções modernas, widescreen correto e suporte planejado a ultrawide.
- Modo de 60 FPS sem acelerar ou quebrar o jogo.
- Teclado e mouse com controle de câmera/mira próprio de PC.
- Controles compatíveis com XInput, incluindo controle Xbox 360.
- Carregamento de mods, inicialmente de dados, texturas e configuração de HUD.
- Substituição de texturas externas, inclusive da HUD.
- Ativação e desativação individual dos elementos da HUD.
- Configuração persistente, recuperação dos padrões e diagnóstico.

Não é um remake em outra engine, um launcher de emulador ou um protótipo visual. Não substitua o PSPRecomp por Unity, Unreal, Three.js ou PPSSPP.

Um emulador pode ser usado externamente como referência de comportamento, não como mecanismo de execução do produto entregue.

## 🔎 3. Auditoria obrigatória antes das decisões

Inspecione o checkout real em `KIT_ROOT`. Registre commit SHA, branch, data da análise, sistema operacional, compilador, ferramentas disponíveis e alterações locais preexistentes. Registre também os caminhos resolvidos do contrato da seção 0. Os caminhos listados abaixo são relativos a `KIT_ROOT`, não ao workspace pai.

Leia, se estiverem presentes no commit:
- README.md e CMakeLists.txt.
- docs/PROFILE_GUIDE.md e docs/SOURCE_PROVENANCE.md.
- include/psprecomp/, src/, tools/ e tests/.
- profiles/vcs/, especialmente host, configuração, build e licenças.

Diferencie o que existe no core, o que pertence ao perfil VCS e o que precisará ser construído para SOCOM. Não trate o renderer, as otimizações ou os endereços de VCS como implementação genérica.

Avalie carregamento ELF/PRX, análise, geração AOT, instruções Allegrex/FPU/VFPU, memória, dispatch, HLE, threads, sincronização, arquivos, gráficos, áudio e controles.

Monte uma matriz:
capacidade | evidência arquivo:símbolo/linha | estado | lacuna para SOCOM | experimento | critério de aprovação.

Use estados distintos: documentado, inspecionado, testado, proposto, desconhecido e bloqueado por insumo. README não é evidência de um teste executado.

Descubra comandos reais na documentação, no código das ferramentas ou em ajuda disponível. Não invente flags, APIs, alvos CMake ou arquivos existentes.

Planeje build e testes do framework sem perfil. Execute apenas os diagnósticos permitidos pela sessão; registre como pendente tudo que não executar.

## 💿 4. Identidade do jogo, insumos e distribuição

Não presuma região, serial, revisão, idioma ou hashes. Comece pelo inventário local de `ISO_ROOT`, preservando a fonte. Solicite dados somente quando não puderem ser determinados pela inspeção autorizada e forem indispensáveis ao próximo experimento. A pasta `GAME_WORK_ROOT` é destinada a derivados preparados posteriormente, não a uma nova cópia da pasta original `iso/`.

Defina um manifesto de variante com:
identificador interno, título, região, revisão, disc ID, SHA-256 do executável e módulos relevantes, entry point, segmentos, bases de carregamento, imports e versão do gerador.

Comece com uma única variante validada. Endereços, assinaturas e patches devem estar associados a ela. Recuse binários incompatíveis com mensagem clara; não tente aplicar offsets de outra versão.

Os insumos devem vir da cópia do usuário, em formato autorizado para análise e aceito pelas ferramentas. Não baixar ROMs, ISOs, assets ou executáveis comerciais.

Trate extração/preparação e eventual decriptação como pré-requisitos externos ao escopo inicial. Não invente um decriptador embutido ou um comando de importação que o kit não fornece.

Mantenha executáveis, imagens de disco, arquivos do jogo, dumps, capturas e saves fora do Git e da CI pública. Não envie esses materiais para serviços externos.

Defina montagem somente leitura dos dados originais e diretório separado para saves, configuração, mods, cache e logs.

Não presuma que C++ gerado ou um executável nativo sejam automaticamente redistribuíveis. Planeje revisão de proveniência/licenças e, inicialmente, um fluxo de geração/build local quando necessário. A licença do framework não concede direitos sobre o jogo.

## 🏗️ 5. Arquitetura e organização propostas

Adote um perfil independente chamado `socom_ftb`, sujeito à validação das convenções do checkout.

Mantenha o core genérico. Coloque endereços, hooks, HLE específico e comportamento de SOCOM no perfil. Mudanças reutilizáveis no core exigem justificativa, teste isolado e verificação de regressão.

Use C++ e o sistema de build do kit; confirme versões exigidas. Avalie o backend gráfico existente antes de escolher reutilização, extração de componentes ou implementação adicional. Não imponha novas bibliotecas sem necessidade demonstrada.

Detalhamento proposto **dentro do kit existente**, subordinado ao workspace da seção 0. Os documentos `CLAUDE.md`, `PROMPT-PLANEJAMENTO.md` e `ESTRUTURA-LOCAL.md` deste pacote ficam na pasta pai; preserve qualquer `CLAUDE.md` já existente dentro do kit. Esta árvore não afirma que os arquivos já existem:

```text
<WORKSPACE_ROOT>/PSPRecomp/
├── include/psprecomp/             # Core upstream: preservar
├── src/                          # Core upstream: preservar
├── tools/                        # Ferramentas upstream
├── tests/                        # Testes upstream
├── docs/                         # Documentação upstream
├── profiles/
│   ├── vcs/                      # Referência; não renomear para SOCOM
│   └── socom_ftb/
│       ├── CMakeLists.txt
│       ├── README.md
│       ├── THIRD_PARTY.md
│       ├── config/
│       │   ├── variants/
│       │   ├── defaults/
│       │   └── schemas/
│       ├── docs/
│       │   ├── 00-feasibility.md
│       │   ├── 01-prd.md
│       │   ├── 02-architecture.md
│       │   ├── 03-reverse-engineering.md
│       │   ├── 04-runtime-and-hle.md
│       │   ├── 05-graphics-and-widescreen.md
│       │   ├── 06-timing-and-60fps.md
│       │   ├── 07-input.md
│       │   ├── 08-hud-and-textures.md
│       │   ├── 09-modding.md
│       │   ├── 10-testing.md
│       │   ├── 11-packaging.md
│       │   ├── 12-backlog-and-gates.md
│       │   └── adr/
│       ├── host/
│       │   ├── bootstrap/
│       │   ├── hle/
│       │   ├── graphics/
│       │   ├── timing/
│       │   ├── input/
│       │   ├── audio/
│       │   ├── hud/
│       │   ├── mods/
│       │   ├── settings/
│       │   ├── diagnostics/
│       │   └── patches/
│       ├── generated/            # AOT; inicialmente local/ignorado
│       ├── data/                 # Somente dados com distribuição autorizada
│       ├── tools/
│       ├── scripts/
│       ├── tests/
│       ├── game/<variant_id>/    # Derivados da ISO; local e ignorado
│       ├── analysis/             # Local; ignorado
│       ├── captures/             # Local; ignorado
│       └── progress/             # Local; ignorado
└── out/                          # Build e staging; ignorados; nunca releases
```

Não crie diretórios vazios ou código fictício apenas para preencher a árvore. Ajuste a granularidade ao que a auditoria justificar.

## 🧬 6. Pipeline de recompilação e fidelidade

Descreva o fluxo verificável:
identificar insumos → analisar executáveis/módulos → mapear código → gerar C++ AOT → compilar → registrar funções/imports → inicializar runtime → carregar dados → executar testes.

Investigue relocations, overlays/módulos carregados dinamicamente, chamadas indiretas, jump tables, callbacks e eventuais escritas em regiões de código. Não pressuponha que SOCOM utiliza cada mecanismo; registre presença ou ausência.

Defina como todos os caminhos de código necessários serão cobertos por AOT ou substituições nativas verificadas. Um módulo carregado durante a partida não pode ficar sem estratégia porque não apareceu no boot.

Não inclua interpretação/JIT de CPU como fallback oculto. Código não coberto deve produzir diagnóstico; uma alternativa híbrida seria mudança explícita de escopo, não cumprimento da recompilação estática.

Preserve semântica de registradores, memória guest, ponteiros de 32 bits, delay slots, alinhamento, operações de ponto flutuante e VFPU que forem usadas.

Planeje testes pequenos e comparações com referência antes de otimizações. Não edite manualmente o corpus gerado como solução permanente: correções devem ser reproduzíveis no gerador, configuração ou camada de patches.

Cada hook deve registrar variante, módulo, localização comprovada, assinatura, convenção de chamada, preservação de estado, efeito esperado, fallback e teste. Endereços ainda desconhecidos ficam explicitamente pendentes.

Verifique se dispatch otimizado, encadeamento direto e fast paths continuam respeitando as substituições registradas.

## ⚙️ 7. Runtime, HLE, áudio e saves

Inventarie somente os serviços efetivamente utilizados e registre cobertura por import/NID.

Planeje semântica correta para threads, prioridades, waits, timers, callbacks, sincronização, leitura de arquivos, savedata, diálogo/utilidades, submissão gráfica e áudio.

Não transforme import não implementado em “retorna sucesso” indiscriminadamente. Stubs de pesquisa devem ser identificáveis, contar chamadas e não ser aceitos como solução final de um caminho obrigatório.

Separe tempo virtual do jogo, tempo de apresentação e relógio de áudio. Inclua prevenção de deadlocks e diagnóstico de busy-waits.

Determine formatos/codecs realmente presentes antes de escolher dependências de áudio e vídeo. Preserve sincronização, pitch, duração e continuidade.

Planeje criar perfil de jogador, iniciar missão, morrer/reiniciar, concluir missão, salvar, fechar o aplicativo e carregar novamente. Diferencie save do jogo de snapshot de emulador; não prometa compatibilidade com savestates.

Backups, gravação atômica e recuperação de configuração/saves devem integrar a especificação.

## 🖥️ 8. Renderização, resolução e widescreen

Meça a projeção original e o viewport realmente utilizados. Não trate a adaptação como simples conversão de 4:3 nem presuma que resolução de apresentação equivale a renderização interna.

Defina separadamente:
resolução da janela, resolução interna 3D, proporção, escala da UI, safe area e política para vídeos/cutscenes.

Priorize 16:9 e 16:10. Planeje 21:9 e 32:9 com critérios explícitos de validação e prioridade definida no backlog.

A cena não deve ser esticada. Avalie política Hor+ preservando FOV vertical; valide câmera, zoom, culling, scissor, transparências, pós-processamento e marcadores projetados.

Investigue apenas os estados/comandos gráficos usados pelo jogo: geometria, texturas, paletas, swizzle, blend, profundidade, render targets e composição 2D/3D.

Mantenha elementos circulares circulares e texto legível. HUD deve admitir ancoragem às bordas ou a uma área central segura em ultrawide.

Vídeos e sequências que não suportem expansão devem preservar aspecto, com barras quando necessário. Não deformar para preencher a tela.

Planeje janela redimensionável, borderless, VSync configurável, DPI, Alt+Tab e recuperação de falhas de dispositivo. Meça o custo de cada melhoria.

## ⏱️ 9. 60 FPS: requisito de comportamento

Primeiro, meça a cadência original de simulação, renderização, apresentação, animação, câmera e áudio. Não assuma 30 FPS apenas pelo console ou ano.

Diferencie explicitamente:
- Apresentar a mesma imagem 60 vezes por segundo.
- Renderizar estados visuais distintos a 60 FPS.
- Atualizar a simulação a 60 Hz.

Somente aumentar o contador de apresentação não atende ao objetivo de fluidez.

Investigue duas estratégias: simulação original com renderização desacoplada/interpolada, ou simulação a 60 Hz com correções de timing verificadas. Escolha por evidência e registre um ADR.

Se usar interpolação, especifique quais estados serão interpolados, snapshots, custo e limitações. Não anuncie “jogo inteiro a 60 FPS” quando somente a câmera recebe atualização adicional.

Se alterar a simulação, audite deslocamento, IA, animações, eventos, física, projéteis, cadência de tiro, recarga, timers de missão, scripts e sincronização audiovisual.

Não use como solução definitiva: dobrar clock, remover esperas indiscriminadamente, acelerar tempo guest, frame generation ou repetir quadros.

Mantenha modo original para comparação e fallback, sem considerá-lo cumprimento do requisito de 60 FPS.

Meta de orçamento: aproximadamente 16,67 ms por quadro. Defina hardware de referência antes de estabelecer promessa de desempenho.

Reporte frametimes, p95/p99, quadros efetivamente novos e tempos observáveis de gameplay. Crie testes comparáveis por tempo real, não apenas por número de frames.

Fixe tolerâncias antes da validação; justifique diferenças por quantização, não determinismo ou condições de referência. Não invente resultados.

## 🖱️ 10. Teclado, mouse e XInput

Implemente conceitualmente uma camada de ações, separando captura de dispositivos, bindings, contextos, ações do jogo e adaptação ao código guest.

Liste ações reais após inspecionar controles e comportamento. Não invente habilidades ou botões que o jogo não possui.

Teclado/mouse:
WASD como padrão proposto; bindings reconfiguráveis; captura relativa do mouse; sensibilidade X/Y e de zoom; inversão opcional; aceleração e suavização desativáveis.

O modo moderno deve controlar câmera e mira de forma apropriada, não apenas converter movimento do mouse em pressionamentos digitais. Identifique os hooks necessários.

Garanta coerência entre câmera, retículo, direção de mira, seleção de alvo e trajetória de disparo. Um mouse que só gira a câmera não prova que a mira funciona.

Trate deltas de mouse como deslocamento, sem aplicar deltaTime novamente indevidamente. Analógicos que representam velocidade angular devem ser integrados pelo tempo.

Controle:
XInput real, analógicos esquerdo/direito, gatilhos independentes, deadzones, curvas, sensibilidade, remapeamento, hot-plug e desconexão segura.

O analógico direito precisa de integração com câmera/mira; não presuma que mapear controles originais do PSP cria automaticamente um esquema dual-stick.

Planeje um preset próximo ao original e outro moderno. Lock-on/assistência de mira devem ter comportamento documentado por dispositivo; não remover mecânicas sem explicitar a mudança.

Menus devem funcionar inteiramente com controle. Prompts devem acompanhar o dispositivo ativo sem oscilar por ruído de analógico.

Ao perder foco, liberar botões e captura do mouse. Prevenir input duplicado, ações presas e conflitos entre menu e gameplay.

## 🧩 11. Texturas externas e controle individual da HUD

Trate estes recursos como dois sistemas independentes.

### 🎨 11.1 Substituição de texturas

Planeje captura/dump local, identificação estável, manifesto de substituição, descoberta de packs, carregamento, cache e fallback para o original.

Use conteúdo, dimensões, formato, paleta e sub-recurso quando necessário. Não dependa apenas do endereço guest. Investigue memória reutilizada, atlas, mipmaps, padding e colisões.

PNG com transparência é o formato inicial proposto; formatos comprimidos entram após avaliar necessidade e licenças. Defina limites de tamanho, memória e quantidade.

Permita texturas de maior resolução sem alterar indevidamente UVs, layout ou proporção. Preserve alpha e convenção de composição.

Hot reload deve ser opcional, acontecer em ponto seguro e evitar hitches ou destruição de recursos ainda usados pela GPU. Pack inválido deve gerar aviso e fallback, não crash.

Use fluxos de texture replacement de emuladores como referência de experiência. Não prometa compatibilidade direta com packs de PCSX2 ou PPSSPP sem adaptador e testes.

### 👁️ 11.2 Visibilidade semântica da HUD

Inventarie os elementos reais e atribua IDs estáveis. Candidatos a investigar, não uma lista já confirmada:
vida, munição, arma, mira, radar/mapa, bússola, objetivos, marcadores, status do companheiro, ordens, mensagens contextuais, legendas e indicadores de dano.

Para cada elemento, documente:
ID, função visual, subpartes, condição de exibição, método de identificação, hook/ponto de desenho, estado de suporte e testes.

Desligar um elemento deve remover todas as suas subpartes visuais sem interromper sua lógica. Ocultar munição não pode alterar disparos; ocultar ordens não pode eliminar as ações correspondentes.

Prefira identificação por função/contexto semântico; quando necessário, combine draw calls, textura, UV, geometria e estado. Defina como detectar e rejeitar correspondências ambíguas.

Não esconda um atlas inteiro quando ele também contém outros widgets. Não use uma textura transparente global nem um retângulo preto como “controle individual”.

Preserve efeitos de estado relevantes mesmo ao suprimir desenho. Não elimine indiscriminadamente atualizações de estado, depth/stencil ou recursos necessários a outros passes.

Texto dinâmico e primitivas sem textura também devem ser considerados. Recursos ainda não mapeados devem aparecer como não suportados, não como toggles falsamente funcionais.

Configuração mínima por elemento: `visible`. Planeje `opacity`, escala, âncora e deslocamento como extensões com prioridade separada.

Presets: original, minimalista, sem HUD de gameplay e personalizado. Legendas e menus de configuração não devem desaparecer automaticamente no preset sem HUD; mantenha controle individual e caminho de recuperação.

Exemplo conceitual de schema, não configuração atualmente suportada pelo PSPRecomp. IDs precisam ser confirmados no inventário:

```json
{
  "schema_version": 1,
  "preset": "custom",
  "elements": {
    "health": { "visible": true },
    "ammo": { "visible": true },
    "crosshair": { "visible": false },
    "squad_status": { "visible": false },
    "subtitles": { "visible": true }
  }
}
```

A aprovação exige alternar cada elemento isoladamente e demonstrar que os demais continuam corretos, inclusive quando compartilham texturas.

## 🧰 12. Sistema de mods

Defina um loader com API/schema versionados e ordem determinística de carregamento.

Manifesto proposto:
id, nome, versão, autor, licença, variante/hash compatível, versão da API, dependências, incompatibilidades, prioridade, recursos e permissões.

Primeira entrega: packs de texturas, presets/layout de HUD, configurações e substituições de dados explicitamente suportadas. Não prometa suporte irrestrito a qualquer formato de asset.

Planeje lista de mods ativos, habilitar/desabilitar, diagnóstico de conflitos, rollback e modo seguro sem mods. Dados originais permanecem intactos.

Proteja resolução de caminhos contra escape do diretório, inclusive arquivos compactados e links. Limite expansão de arquivos, consumo de memória e leitura de imagens.

Separe alterações de dados de alterações de código:
patches em instruções MIPS na memória não devem ser tratados como se automaticamente alterassem o C++ AOT já compilado.

Para mods de gameplay/código, investigue hooks registrados, substituições nativas ou regeneração do corpus. Declare quais mudanças exigem novo build, reinício ou apenas recarga de dados.

Scripts/plugins executáveis ficam em fase posterior, mediante ADR de API/ABI, segurança, isolamento, permissões e compatibilidade. Não carregar DLLs arbitrárias silenciosamente.

## 🛠️ 13. Configuração, diagnóstico e distribuição

Planeje uma interface nativa para vídeo, controles, HUD e mods; não invista primeiro em um launcher elaborado enquanto o jogo não executa.

Configurações precisam de validação, schema versionado, migração, restauração e gravação atômica. Separe configuração da instalação dos arquivos originais.

Logs devem registrar build, variante, mods, patches ativos e falhas de HLE. Não incluir dados proprietários ou dumps completos em relatórios enviados automaticamente.

Forneça modos de diagnóstico para imports desconhecidos, código não coberto, frames, HUD e identificação de texturas. Desative instrumentação pesada em produção.

Pacote futuro: executável/gerador autorizado, dependências permitidas, licenças, instruções de preparação local e verificação de compatibilidade. Nunca embutir os arquivos comerciais do jogo.

Aplicar o contrato de versões da seção 0: cada pacote concluído em `DIST_ROOT/<versão>/`, preparação em `BUILD_ROOT/staging/`, sem sobrescrever versões e sem guardar dados mutáveis do jogador no pacote. Planejar scripts e schemas; não implementá-los nesta sessão.

## ✅ 14. Estratégia de testes e marcos

Separe testes públicos com fixtures próprias de testes locais que precisam do jogo. Não publicar assets, saves ou capturas de referência na CI.

Crie requisitos rastreáveis `REQ-*`, testes `TEST-*`, pesquisas `SPIKE-*` e marcos `GATE-*`.

Planeje, nesta ordem de dependências:
G0 — confirmação do workspace e das três pastas, auditoria do kit local e especificação dos insumos.
G1 — variante identificada, framework testado e análise reproduzível.
G2 — boot/menu nativos com diagnóstico, sem fallback de CPU oculto.
G3 — primeira missão jogável no comportamento original, com áudio e save/load.
G4 — controles modernos e widescreen validados.
G5 — 60 FPS validado temporalmente e visualmente.
G6 — texturas, HUD individual e loader de mods validados.
G7 — regressão da campanha, empacotamento/reprodução do build e validação de distribuições versionadas em `DIST_ROOT`.

Permita pesquisas paralelas, mas não esconda dependências. G0 pode ser concluído sem binário; gates dependentes do jogo ficam bloqueados, não aprovados ficticiamente.

Cobertura de integração:
boot, menus, perfil, briefing, missão, ordens, combate, objetivos, morte/reinício, conclusão, áudio, saves, retomada após reiniciar aplicativo e estabilidade prolongada.

Cubra combinações representativas de resolução, FPS, input e mods; priorize interações de maior risco. Teste cada toggle da HUD separadamente e todos em conjunto.

Para fidelidade, use referência documentada de hardware original ou emulador com configuração e versão registradas. Diferencie diferenças do jogo, do port e da própria referência.

Um boot bem-sucedido não equivale a campanha compatível; uma missão não equivale a cobertura de todas as missões.

Incluir os critérios da seção 0.6 na matriz de testes: preservação da ISO, caminhos com espaços, execução com diretório corrente diferente, duas versões coexistentes, colisão de nome recusada, falha de publicação, verificação dos checksums, lista de arquivos permitidos e preservação dos dados do jogador.

## 📋 15. Documentos e formato de cada feature

Produza os documentos previstos na árvore, com conteúdo real, não apenas títulos. Para as specs geradas pelo planejamento, use `<WORKSPACE_ROOT>/PSPRecomp/profiles/socom_ftb/docs/` quando a sessão permitir escrita. Não coloque specs de desenvolvimento, builds temporários ou cópias da ISO em `dists/`. Quando não houver evidência, preencha a investigação necessária e marque o ponto como pendente.

Cada feature deve conter:
objetivo, escopo, não objetivos, evidência, dependências, pontos de integração, schema/API proposta, estados de erro, fallback, riscos, testes, critérios de aceite e Definition of Done.

Cada tarefa do backlog deve indicar:
ID, prioridade, dependências, arquivos/componentes candidatos, experimento/implementação, teste, critério de conclusão e confiança.

Crie ADRs para:
limite core/perfil; backend gráfico; estratégia de 60 FPS; integração de câmera/mira; identificação da HUD; pipeline de texturas; extensões AOT/mods; distribuição/proveniência; workspace e resolução de caminhos; versionamento/publicação de releases; persistência de dados entre versões.

Prioridades:
P0 — fidelidade básica, execução nativa e campanha;
P1 — melhorias obrigatórias de PC, 60 FPS, input, texturas/HUD/mods declarativos;
P2 — extensões como plugins executáveis, recursos avançados e outras plataformas.

Prioridade menor significa implementação posterior, não autorização para declarar o produto final pronto sem cumprir os requisitos obrigatórios.

Multiplayer, servidores, cross-play, novos conteúdos, troca de engine e upscale por IA ficam fora da primeira entrega. Eventuais dependências de rede para o fluxo offline devem ser investigadas, não ignoradas.

## 🚦 16. Regras de execução e resposta final desta sessão

Não inventar endereços, offsets, assinaturas, hashes, NIDs, funções do jogo, compatibilidade, métricas ou resultados de testes.

Não apresentar uma proposta de API/schema como recurso já existente. Não interpretar ausência de evidência como prova de impossibilidade.

Não copiar componentes de outros projetos sem verificar licença e proveniência. Separe referência comportamental de código incorporado.

Não misturar otimização, correção de semântica e várias features grandes no mesmo passo. Planeje alterações pequenas, reversíveis e verificáveis.

Caso use subagentes, defina responsabilidades separadas para auditoria, runtime, gráficos/timing, input, HUD/mods e QA. Tenha um integrador único e evite edições concorrentes no corpus AOT.

Documentação em português, identificadores de código em inglês. Use Markdown com títulos claros e emojis moderados.

Encerre esta sessão entregando:
1. Diagnóstico baseado no checkout local, mapa de caminhos confirmado e limites da análise.
2. Arquitetura e árvore revisadas.
3. Matriz de requisitos, lacunas e evidências.
4. Especificações e ADRs.
5. Backlog por marcos com critérios mensuráveis.
6. Insumos ausentes e quais tarefas eles bloqueiam.
7. Primeiro experimento recomendado, seu teste e condição de sucesso.
8. Plano de empacotamento por versão em `DIST_ROOT`, com proteção da ISO, releases anteriores e dados do jogador.

Pare após o planejamento. Não declare o port implementado nem inicie sua programação sem a próxima autorização.
