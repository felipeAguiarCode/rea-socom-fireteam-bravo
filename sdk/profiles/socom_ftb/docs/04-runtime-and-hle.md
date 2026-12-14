# 🧠 04 — Runtime, HLE, áudio e saves

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [03-reverse-engineering](03-reverse-engineering.md) · [05-graphics-and-widescreen](05-graphics-and-widescreen.md) · [06-timing-and-60fps](06-timing-and-60fps.md) · [07-input](07-input.md) · [09-modding](09-modding.md) · [10-testing](10-testing.md) · [11-packaging](11-packaging.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md) · [ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md)

> **Leitura obrigatória.** O core do PSPRecomp **não implementa nenhum serviço HLE**: ele só registra e despacha por NID (`src/runtime.cpp:488-490, 1149-1190`). Toda a semântica de SO, áudio e mídia hoje está no perfil VCS (`profiles/vcs/host/vcs_profile.cpp`, 10.484 linhas), misturada a hooks do GTA VCS. Este documento planeja um **fork com proveniência** dessas partes genéricas ([ADR-0001](adr/ADR-0001-limite-core-perfil.md)) e o HLE novo exigido pelo SOCOM.
>
> Os nomes de funções aparecem só quando estão literalmente no código do kit. Os demais ficam "a confirmar (SPIKE-RE-003)". Nada aqui foi executado.

---

## 1. Objetivo e escopo

**Objetivo.** Garantir que os serviços do sistema operacional usados pelo jogo tenham semântica correta e diagnosticável, sem retornar sucesso indiscriminadamente. A cobertura precisa sustentar o boot (G2), a primeira missão com áudio e save/load (G3) e a campanha (G7).

**Escopo.**
- Os 258 imports do BOOT.BIN.
- Threads, sincronização, timers e callbacks.
- Arquivos e UMD.
- Módulos dinâmicos.
- Savedata e sceUtility.
- Rede e USB em modo offline.
- A interface de GE e Display (os detalhes gráficos ficam no [05](05-graphics-and-widescreen.md)).
- Áudio (sceAudio, SasCore, Atrac3plus) e vídeo PMF (sceMpeg).
- Relógios.
- Deadlock e busy-wait.
- Diagnóstico.
- Fluxo de saves.

**Não objetivos.**
- Multiplayer, ad hoc, infraestrutura, servidores e voz por USB.
- Compatibilidade com savestates de emulador.
- Compatibilidade garantida com saves de PSP real (P2, depende de insumo opcional).
- HLE de bibliotecas que o jogo não importa (por exemplo, `InterruptManager`, `sceHttp`, `sceSsl`, que não estão na tabela de imports).

---

## 2. Panorama da cobertura

Cruzamento feito em 2026-10-05, somente leitura. Os NIDs foram reextraídos do BOOT.BIN dentro da ISO e comparados com `src/`, `include/`, `configs/` e `profiles/vcs/host/`.

**Legenda dos estados**
- **vcs-registrado:** há `register_hle` no perfil VCS. É reaproveitável por fork, mas a semântica precisa ser revista para o SOCOM.
- **core-nome:** só o nome existe no core (`src/nid_registry.cpp`, `configs/nids.csv`); não há handler.
- **ausente:** não aparece no kit.

| Biblioteca | Imports | vcs-registrado | core-nome | ausente | Gate | Destino |
|---|---:|---:|---:|---:|---|---|
| IoFileMgrForUser | 16 | 10 | 1 | 5 | G2 | Fork + completar |
| ModuleMgrForUser | 7 | 3 | 0 | 4 | G2 | Fork + carga por allowlist (§6) |
| StdioForUser | 3 | 0 | 0 | 3 | G2 | Novo |
| SysMemUserForUser | 6 | 5 | 1 | 0 | G2 | Fork + `sceKernelPrintf` → log |
| ThreadManForUser | 35 | 29 | 0 | 6 | G2 | Fork + completar |
| UtilsForUser | 4 | 1 | 0 | 3 | G2 | Fork + completar |
| sceSuspendForUser | 5 | 5 | 0 | 0 | G2 | Fork |
| sceAudio | 12 | 9 | 0 | 3 | G3 | Fork + completar |
| sceSasCore | 19 | 19 | 0 | 0 | G3 | Fork |
| sceWlanDrv | 2 | 1 | 0 | 1 | G2 | Offline |
| sceNet | 4 | 0 | 0 | 4 | G2 | Offline |
| sceNetInet | 22 | 0 | 0 | 22 | G2 | Offline |
| sceNetApctl | 7 | 0 | 0 | 7 | G2 | Offline |
| sceNetAdhoc | 7 | 0 | 0 | 7 | G2 | Offline |
| sceNetAdhocctl | 6 | 0 | 0 | 6 | G2 | Offline |
| sceNetResolver | 5 | 0 | 0 | 5 | G2 | Offline |
| sceUtility | 12 | 4 | 0 | 8 | G2/G3 | Fork (savedata) + novo (demais) |
| sceMpeg | 26 | 24 | 0 | 2 | G3 | Fork + completar |
| sceUmdUser | 8 | 6 | 0 | 2 | G2 | Fork + completar |
| sceDmac | 1 | 0 | 0 | 1 | G2 | Novo |
| sceRtc | 1 | 1 | 0 | 0 | G2 | Fork |
| sceAtrac3plus | 11 | 8 | 0 | 3 | G3 | Fork + completar |
| sceAudioRouting | 1 | 0 | 0 | 1 | G3 | Novo |
| sceImpose | 1 | 0 | 0 | 1 | G2 | Novo |
| sceOpenPSID | 1 | 0 | 0 | 1 | G2 | Novo (valor sintético) |
| scePower | 2 | 2 | 0 | 0 | G2 | Fork |
| Kernel_Library | 3 | 0 | 0 | 3 | G2 | Novo |
| LoadExecForUser | 3 | 1 | 0 | 2 | G2 | Fork + completar |
| sceCtrl | 2 | 2 | 0 | 0 | G2 | Fork → camada de input ([07](07-input.md)) |
| sceDisplay | 7 | 6 | 0 | 1 | G2 | Fork → [05](05-graphics-and-widescreen.md)/[06](06-timing-and-60fps.md) |
| sceGe_user | 15 | 13 | 0 | 2 | G2 | Fork → [05](05-graphics-and-widescreen.md) |
| sceUsb | 4 | 0 | 0 | 4 | G2 | Offline |
| **Total** | **258** | **149** | **2** | **107** | | |

**Observações medidas**
- Todos os stubs têm versão `0x0011`.
- Atributos de stub: `0x4001` na maioria; `0x4000` em SysMem e sceSuspend; `0x4009` em sceSasCore; `0x0009` em sceNet*, sceMpeg e sceAtrac3plus; `0x0001` em Kernel_Library.
  - Hipótese a confirmar: o atributo distingue bibliotecas resolvidas depois da carga de módulos.
  - Isso não muda o HLE: os imports são estáticos no BOOT.BIN e o core os resolve por `register_hle`.
- O jogo **não** importa `sceHttp`, `sceSsl` nem `InterruptManager`, mas contém `USRDIR/RUN/SOCOM_PSP_FB_16.cer` (certificado DER X.509). Isso é evidência de recurso online, que está fora do escopo.
- **Nenhum dos 107 NIDs ausentes tem nome no kit.** A nomeação verificada por SHA-1 é o [SPIKE-RE-003](03-reverse-engineering.md#spike-re-003--inventário-de-nids-com-nomes), e o método foi validado em 88/88 nomes do core.

A tabela completa por NID está no [Anexo A](#anexo-a--tabela-completa-dos-258-imports).

---

## 3. ⚖️ Política de suporte HLE e stubs (REQ-RT-014)

### 3.1 Classes de suporte (proposta)

| Classe | Significado | Comportamento em runtime | Aceito em gate? |
|---|---|---|---|
| `implemented` | Semântica completa para os usos observados, com teste | Normal | Sim |
| `offline` | Recurso fora do escopo (rede, USB). Responde com a semântica **documentada** de "ausente/desligado/não conectado", com fonte citada | Retorna o código/estado documentado; contador; log na primeira chamada com PC | Sim, se o fluxo offline for validado |
| `research` | Stub de pesquisa provisório para avançar a investigação | Contador + log de toda chamada (PC, args); **só ativo com a flag de diagnóstico** | **Não**: qualquer chamada no caminho validado reprova o gate |
| `fatal` (padrão) | Não implementado | `stop("Missing HLE import …")`, comportamento atual do core (`src/runtime.cpp:1158-1162`), com relatório | Não, se for alcançado |

**Regras**
- Nenhum import vira "retorna 0/sucesso" sem classe e justificativa.
- Um NID sem nome verificado não pode ser `implemented` nem `offline`: sem nome não há semântica documentável.
- A classe `offline` exige citar a fonte do código de erro ou estado.
  - Fontes de referência factual: headers do PSPSDK e o comportamento observado em referência externa registrada.
  - O PPSSPP é GPL: serve só de referência comportamental, sem copiar código ([ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md)).

### 3.2 API proposta (perfil, não core)

```cpp
// PROPOSTA — profiles/socom_ftb/host/hle/hle_table.hpp (não existe)
enum class HleSupport : std::uint8_t { Implemented, Offline, Research, Fatal };

struct HleEntry {
    std::string_view library;   // ex.: "IoFileMgrForUser"
    std::uint32_t    nid;
    std::string_view name;      // nome verificado (SPIKE-RE-003) ou vazio
    HleSupport       support;
    std::string_view source;    // referência da semântica (doc/observação)
    void (*fn)(psprecomp::Runtime &, psprecomp::AllegrexContext &);
};

// Registra via psprecomp::Runtime::register_hle(library, nid, fn) e envolve
// cada handler com contadores; Research só é instalado com --diag-research.
void install_hle_table(psprecomp::Runtime &rt, std::span<const HleEntry> table,
                       const HleInstallOptions &options);
```

Na inicialização, o perfil confere a tabela de imports do ELF contra a tabela HLE e escreve um resumo no log: 258 = `implemented` + `offline` + `research` + `fatal`. Imports `fatal` alcançáveis em G2/G3 bloqueiam o gate.

---

## 4. 🧵 Núcleo de SO: threads, sincronização, timers, callbacks e memória (F-RT-1)

| Campo | Conteúdo |
|---|---|
| Objetivo | Semântica fiel de threads, prioridades, esperas, timers, callbacks e partições de memória para o jogo multithread |
| Escopo | ThreadManForUser (35), SysMemUserForUser (6), sceSuspendForUser (5), UtilsForUser (4), Kernel_Library (3), StdioForUser (3) e o sentinela de retorno de thread/interrupção |
| Não objetivos | Preempção por tempo real de hardware; interrupções diretas (o jogo não importa `InterruptManager`) |
| Evidência | VCS registra 29/35 ThreadMan (`vcs_profile.cpp:5428-6307`), SysMem (`:5360-5412`), Suspend (`:6354-6377`), Utils (`:6380-6411`). Core: identidade de thread e geração de troca (`src/runtime.cpp:113-135`), hook de starvation (`runtime.hpp:359-373`), sentinelas 0x0/0x4 (`vcs_profile.cpp:5353-5354`), `install_starvation_preemption` (`:9473`) |
| Dependências | SPIKE-RE-003 (nomes dos 6 ThreadMan, 3 Utils, 3 Kernel_Library e 3 Stdio ausentes); SPIKE-RE-007 (mapa de threads) |
| Pontos de integração | Dispatcher do core (pontos de troca nas chamadas HLE), relógio virtual ([06](06-timing-and-60fps.md)), áudio (threads de áudio bloqueadas por canal), GE (callbacks de sinal/fim) |
| Schema/API (proposta) | Scheduler do fork com prioridade estrita entre threads prontas em cada ponto de troca. Pontos de troca: chamadas HLE bloqueantes, `sceKernelDelayThread`/`…CB`, waits com timeout e o hook de starvation para threads longas sem HLE |
| Estados de erro | UID inválido → código de erro do kernel documentado; wait com timeout → código de timeout; deleção de objeto com waiters → waiters acordados com erro; stack/partição insuficiente → erro, nunca alocação silenciosa fora do mapa |
| Fallback | Nenhum silencioso. Deadlock vira relatório (§12) |
| Riscos | Diferenças de ordem de escalonamento alteram a IA/lógica; callbacks executados fora de waits `CB`; busy-waits dependentes do tempo |
| Testes | TEST-RT-009, TEST-RT-016 |
| Critérios de aceite | Fixtures de semáforo, event flag, callback, delay e wait-end idênticas à semântica documentada; boot e missão 1 sem deadlock |
| DoD | Fork com cabeçalho de proveniência; 0 endereços do VCS; testes públicos portados de `run_profile_self_tests` (`vcs_profile.cpp:9504+`) sem PCs do VCS |

**Detalhes de semântica**
- **Prioridade:** em cada ponto de troca roda a thread pronta de maior prioridade (menor valor numérico na convenção PSP, a confirmar nos docs de referência). Em empate, a ordem é FIFO.
- **Callbacks:** só executam em esperas `CB` ou via chamada explícita de processamento.
  - Os callbacks registrados pelo jogo e com nome no kit são UMD (`sceUmdRegisterUMDCallBack`, `0xAEE7404D`) e exit (`sceKernelRegisterExitCallback`, `0x4AC57943`).
  - **Proposta:** ao fechar a janela, sinalizar o exit callback e aguardar um tempo limite antes de encerrar. O comportamento deve ser documentado e testado (TEST-RT-013).
- **Timers e tempo:**
  - `sceKernelGetSystemTime*` e `sceKernelSysClock2USec` (nomes no core) leem o **relógio virtual** (§11), nunca o relógio do host diretamente.
  - Delays acordam por tempo virtual.
- **Memória:** as partições seguem o fork do SysMem do VCS. A arena do usuário começa após a imagem do módulo, que é calculada no bootstrap (`profiles/vcs/host/main.cpp:157-301`). O BSS de `0x11F824` é zerado pelo loader do core (`src/elf32.cpp:189-204`).
- **Stdio e Printf:**
  - Os 3 NIDs de StdioForUser, ainda sem nome, ficam como hipótese: descritores padrão, a confirmar.
  - `sceIoWrite` em descritores de stdout/stderr e `sceKernelPrintf` (`0x13A5ABEF`) vão para o log de diagnóstico, nunca para arquivos do jogo.

---

## 5. 📁 Arquivos, UMD e caminhos (F-RT-2)

| Campo | Conteúdo |
|---|---|
| Objetivo | Leitura correta e somente leitura dos dados do jogo, com caminhos seguros e diagnóstico |
| Escopo | IoFileMgrForUser (16), sceUmdUser (8), `translate_path`, acesso raw `disc0:/sce_lbn…`, prefixos `disc0:`/`umd0:`/`ms0:`, ponto de extensão do VFS de mods |
| Não objetivos | Escrita em `disc0:`/`umd0:`; leitura direta da ISO pelo runtime nesta fase (o game root é GAME_WORK_ROOT preparado em G1) |
| Evidência | VCS IoFileMgr `vcs_profile.cpp:8776-9301`, raw UMD `:9095-9110`; core `translate_path` (`src/runtime.cpp:498-510`: remove prefixo de dispositivo, recusa `..`). Nomes no core: `sceIoOpen`, `sceIoClose`, `sceIoRead`, `sceIoWrite`, `sceIoLseek`, `sceIoGetstat`, `sceIoDevctl`, `sceIoChangeAsyncPriority`, `sceIoDopen`, `sceIoDread`, `sceIoDclose` |
| Dependências | F-RE-1 (GAME_WORK_ROOT); SPIKE-RE-003 (5 IoFileMgr e 2 UMD ausentes); [ADR-0009](adr/ADR-0009-workspace-caminhos.md), [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md) |
| Pontos de integração | VFS de mods ([09](09-modding.md)), texturas ([08](08-hud-and-textures.md)), SPIKE-RE-004/006 (detecção de módulos e contêineres) |
| Schema/API (proposta) | Resolvedor `GuestPathResolver`: `disc0:`/`umd0:` → game root somente leitura; `ms0:` → `%LOCALAPPDATA%\SOCOM-FTB\<variant>\ms0\` (sandbox), só se o jogo usar `ms0:` diretamente fora do savedata (desconhecido; logar) |
| Estados de erro | Arquivo inexistente → código de erro documentado + log; tentativa de escrita em disco → erro + log; caminho com escape (`..`, absoluto do host, drive letter, reparse point) → recusa + log |
| Fallback | Nenhum. Arquivo de mod inválido cai para o original (via [09](09-modding.md)) |
| Riscos | I/O assíncrono: `sceIoChangeAsyncPriority` é importado, o que sugere uso de async. Os nomes dos 5 ausentes estão pendentes. Diferenças de maiúsculas e minúsculas (`Credits.pmf`, `loadscreen.tex`, `ERRE.raw` no disco); timing de leitura UMD |
| Testes | TEST-RT-010, TEST-RT-017 |
| Critérios de aceite | 0 escritas fora do diretório do usuário; ISO e GAME_WORK_ROOT com hash inalterado após uma sessão; todos os arquivos abertos no boot e na missão 1 resolvidos |
| DoD | Log de I/O sob flag (padrão do `PSPRECOMP_IO_DIAG` do VCS); fixtures públicas de segurança de caminho |

**UMD:** a mídia está sempre presente e pronta. O callback de UMD é disparado na ativação, conforme a semântica documentada. Os 2 NIDs ausentes (`0xE83742BA`, `0x6AF9B50A`) ficam pendentes de nome.

---

## 6. 🧩 Módulos dinâmicos (F-RT-3, [ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md))

| Campo | Conteúdo |
|---|---|
| Objetivo | Atender as cargas de módulo do jogo sem AOT de bibliotecas Sony e sem esconder módulos desconhecidos |
| Escopo | ModuleMgrForUser (7 imports), allowlist dos 7 PRX de `USRDIR/RUN/PRX` (hashes em [03](03-reverse-engineering.md) §7) |
| Não objetivos | Carregar, decriptar ou executar o conteúdo dos PRX |
| Evidência | O VCS registra start, stop e unload (`0x50F0C1EC`, `0xD1FF982A`, `0x2E0911AA`; `vcs_profile.cpp:8725-8770`) com tabela `loaded_modules` e "fake loads". Os 4 NIDs de carga do SOCOM estão ausentes e sem nome |
| Dependências | SPIKE-RE-003 (nomes), SPIKE-RE-004 (o que é carregado e quando) |
| Pontos de integração | IoFileMgr (cargas por fd, se houver); HLE das bibliotecas exportadas (Atrac3plus, Mpeg, SasCore e codecs) |
| Schema/API (proposta) | `ModuleAllowlist { guest_path → {module_name, sha256 do arquivo em GAME_WORK_ROOT} }`. A carga confere o SHA do arquivo preparado e devolve um UID positivo; start devolve status 0; o log registra caminho, flags e UID |
| Estados de erro | Caminho fora da allowlist ou SHA divergente → `stop` com diagnóstico (caminho, PC, thread); UID inválido em start/stop/unload → código de erro (como no VCS: `0x8002012E`, `vcs_profile.cpp:8740-8770`) |
| Fallback | Nenhum. Um módulo desconhecido exige plano (AOT ou HLE) antes do gate |
| Riscos | O jogo pode testar o retorno de module_start de forma específica; a ordem de carga pode importar para a inicialização de bibliotecas HLE |
| Testes | TEST-RT-011 |
| Critérios de aceite | As 7 cargas atendidas e logadas em boot e missão; 0 cargas desconhecidas |
| DoD | Allowlist gerada a partir do manifesto de variante (não codificada à mão em dois lugares) |

**Modo estrito (proposta):** com a flag de diagnóstico, uma chamada a uma biblioteca HLE antes da carga do módulo correspondente gera aviso. Isso detecta diferenças de ordem sem alterar o comportamento padrão.

---

## 7. 💾 Savedata, sceUtility e fluxo de saves (F-RT-4)

| Campo | Conteúdo |
|---|---|
| Objetivo | Saves do jogo corretos, persistentes entre versões do port e protegidos contra corrupção |
| Escopo | Diálogo de savedata do sceUtility (4 NIDs registrados no VCS: `0x50C4CD57`, `0x9790B33C`, `0xD4B95FFB`, `0x8874DBE0`), os outros 8 NIDs (sysparam e netconf, segundo a classificação provisória do plano, com nomes pendentes) e a persistência em disco |
| Não objetivos | Criptografia de save compatível com PSP real (desconhecida; P2). Os save states de PC estão em §7.1, separados do save do jogo |
| Evidência | Savedata do VCS em `vcs_profile.cpp:2203-2290` e `:7163-7222`. Hoje grava em `config.executable_directory / "SAVEDATA"` (`:2211`), **incompatível com o contrato** (pacote imutável) |
| Dependências | [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md); SPIKE-RE-003; SPIKE-RE-009 (sysparam e diálogos) |
| Pontos de integração | Configuração do usuário (idioma, botão de confirmação etc. via sysparam), [11-packaging](11-packaging.md) (migração entre versões) |
| Schema/API (proposta) | Destino `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\saves\SAVEDATA\<gameName><saveName>\`. Gravação atômica: escrever em `…\.<dir>.tmp-<pid>\`, flush, renomear o diretório anterior para `<dir>.bak` (1 geração) e promover o temporário com `MoveFileEx` no mesmo volume. Leitura: validar os arquivos esperados e cair para `.bak` com log se o primário estiver incompleto |
| Estados de erro | Disco cheio, permissão negada ou arquivo bloqueado → status de erro do diálogo documentado, sem crash; save corrompido → aviso + `.bak`; sem `.bak` → status "sem dados" |
| Fallback | `.bak`; nunca apagar os dois |
| Riscos | Semântica de status do diálogo (init/update/shutdown) sensível a tempo; o jogo pode exigir campos específicos no PARAM.SFO do save |
| Testes | TEST-RT-012, TEST-RT-013 |
| Critérios de aceite | Fluxo completo do TEST-RT-013 aprovado; falha simulada no meio da gravação preserva o save anterior |
| DoD | Nenhum save na pasta do executável; schema/versão do diretório de dados registrado conforme o ADR-0011 |

**Fluxo obrigatório (TEST-RT-013, local):**
1. Criar perfil.
2. Briefing.
3. Iniciar a missão 1.
4. Morrer.
5. Reiniciar.
6. Concluir.
7. Salvar.
8. Fechar o aplicativo.
9. Reabrir.
10. Carregar.

O progresso deve corresponder ao salvo. O teste também inclui fechar durante a gravação, por kill do processo, e verificar a recuperação.

**Save do jogo ≠ snapshot.** O save do jogo (perfil, campanha) segue o fluxo acima. Os save states (§7.1) são um recurso de PC à parte, em outro diretório, e não alteram o savedata.

**sysparam e diálogos.** Os valores devolvidos ao jogo vêm da configuração do usuário, com padrões documentados:
- idioma;
- botão de confirmação;
- nickname;
- formato de data e hora.

O nickname padrão é genérico e **nunca** lido do sistema. O diálogo de netconf responde como indisponível ou cancelado, coerente com o modo offline e com classe `offline` (§8).

### 7.1 Save states de PC (implementado em 2026-10-06)

Pedido do usuário: salvar e carregar em slots a partir do menu de pausa, como nos remasters de Tomb Raider, e, ao morrer, LOAD LAST SAVE / RESTART MISSION / RETURN TO MAIN MENU. Código em `host/socom_savestate.inc` (captura e restauração), `host/socom_savefile.{hpp,cpp}` (arquivo do slot) e `host/socom_hud_options.inc` (menus).

**O que é salvo.** A máquina emulada inteira, porque o jogo não tem save no meio da missão:
- **Memória:** RAM (32 MiB) e VRAM (2 MiB).
- **CPU:** contexto da thread corrente; as demais threads estão nos registros do kernel HLE.
- **Kernel HLE:** threads, continuações, semáforos, event flags, callbacks, pools, partições, sub-interrupções.
- **Tempo:** relógio virtual e índice de vblank.
- **GE:** estado, listas e callbacks pendentes.
- **Áudio:** canais, vozes SAS com reverb, contextos Atrac e Mpeg.
- **Arquivos abertos** (fd, origem e posição) e o mapa de setores do UMD virtual.

Não são serializados os recursos só do host:
- decodificadores FFmpeg: reabrem sob demanda, e o Atrac busca `sample_position`, então a música continua de onde estava;
- handles de arquivo: são reabertos na posição salva;
- dispositivo de áudio: reinicia com timeline nova;
- cache de texturas DX12: revalida o conteúdo a cada quadro.

**Ponto de captura e restauração.** Dentro do HLE de leitura do pad (`sceCtrlReadBuffer*`):
- O código gerado chama import gravando `$ra`, apontando `pc` para o stub e voltando ao dispatcher. Durante um HLE não há quadro traduzido na pilha nativa.
- Restaurar equivale a uma troca de thread:
  - o contexto vira o salvo (pc = `$ra` da leitura do pad, `$v0` já preenchido);
  - `set_runtime_thread_identity(-1)` e depois `(uid)` invalidam a geração de contexto, para o wrapper do import não sobrescrever o pc.
- Após a carga:
  - o limitador de quadros reancora (o relógio virtual saltou);
  - os painéis do host fecham.
- Se o slot foi salvo com a pausa aberta, um START forçado retoma o jogo.

**Arquivo.**
- Cabeçalho `SOCOMSS1` com hora, missão e tamanhos, seguido do payload comprimido com a Compression API do Windows (XPRESS + Huffman, `Cabinet.lib`).
- A gravação vai para `.tmp` e depois é renomeada, então um crash não deixa slot pela metade.
- O payload começa com:
  - magic e versão;
  - impressão digital dos `sizeof` dos registros copiados byte a byte;
  - tamanhos de RAM e VRAM.

  Um slot de outro build é recusado **antes** de qualquer escrita.

**Medido (missão 1, 2026-10-06):**

| Medida | Resultado |
|---|---|
| Tamanho do slot | 34 MiB brutos → 9,2 MB no disco |
| Compressão e gravação | 120–180 ms, em thread separada; o jogo só paga a cópia |
| Carga | Instantânea, sem tela de loading |
| Áudio após a carga | 15,4 s capturados em WAV, 0 janelas silenciosas, 0 saturações |

**START (início da missão).**
- Gravado sozinho 120 vblanks depois que o ator do jogador local (0x08D1A9B8) aparece com a HUD em estado 1 (CHUD Root +0x1B94) e sem pausa.
- RESTART MISSION da tela de falha carrega o START, se ele for da missão que falhou (anotada quando o ator aparece, porque no relatório o caminho já é `RUN\UI\default.zdb`). Isso recomeça na hora.
- O △ REPLAY MISSION do próprio jogo volta ao briefing e só é usado quando não há START da missão.

**Tela de falha.**
- Detectada por: buffer de título 0x08D8A72C = `MISSION FAILURE` e ator nulo. Medido por morte real e por ABORT.
- Na tela, ✕ (sem ação nativa) é mascarado do jogo e abre o painel MISSION FAILED.
- Uma escolha (ou ○/△ do próprio relatório) trava a detecção até o título mudar, porque o buffer continua dizendo MISSION FAILURE durante o carregamento seguinte.

**Diretório.** `%LOCALAPPDATA%\SOCOM-FTB\<variante>\savestates\slot{0..12}.sst` (slot 0 = START), ao lado de `saves` e `config` ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)).

**Caminhos relocáveis (2026-10-07).** Os caminhos de host dentro do slot (arquivos abertos, fontes de vídeo e ATRAC, mapa de setores do UMD) são gravados como `<GAME>/…` quando estão na pasta do jogo e `<PLAYER>/…` quando estão nos dados do jogador. Assim um slot continua válido depois de reimportar a ISO para outra pasta ou de usar outra versão do pacote. Slots antigos, com caminhos absolutos, continuam carregando.

**Canal de controle (testes).** `SAVESTATE n` e `LOADSTATE n` (n = 0 para START) pedem a mesma operação dos menus, atendida na próxima leitura do pad. `MISSIONEND <código>` encerra a missão pelo caminho do próprio jogo (§ fim de missão em `host/socom_test_mission.inc`: código 1 = objetivos concluídos).

**Prefixos VFPU (CORE-03, TASK-G1-05).** O contexto padrão do core inicia os prefixos de origem e destino da VFPU em 0 (difusão da lane x), e não na identidade `0xE4` com que uma thread do PSP nasce; a primeira instrução VFPU com prefixo de cada thread leria as lanes erradas. O perfil corrige onde as threads nascem: o contexto da thread principal e o de cada `sceKernelStartThread` recebem `eat_vfpu_prefixes()`. A correção no core (valor inicial do `RegisterBank`) fica como proposta upstream, porque mudaria um cabeçalho incluído por todas as 1.007 unidades geradas.

---

## 8. 📡 Rede, USB e periféricos em modo offline (F-RT-5)

| Campo | Conteúdo |
|---|---|
| Objetivo | O fluxo offline (campanha) nunca trava nem simula conexão |
| Escopo | sceNet (4), sceNetInet (22), sceNetApctl (7), sceNetAdhoc (7), sceNetAdhocctl (6), sceNetResolver (5), sceWlanDrv (2), sceUsb (4); `usbpspcm.prx`; sceImpose (1), sceOpenPSID (1), sceAudioRouting (1), sceDmac (1) |
| Não objetivos | Multiplayer, ad hoc, infraestrutura, voz/USB, cross-play |
| Evidência | 52/53 NIDs de rede ausentes; o VCS registra só `sceWlanDrv 0xD7763699`, com comentário que "reporta o switch como desligado em vez de alegar rádio ligado/conectado" (`vcs_profile.cpp:7827-7828`) |
| Dependências | SPIKE-RE-003 (nomes); SPIKE-RE-008 (quando e como o single player chama rede e USB) |
| Pontos de integração | Menus online do jogo (devem mostrar indisponível), sceUtility netconf (§7) |
| Schema/API (proposta) | Classe `offline` (§3) por NID. Estado global "WLAN desligado / sem adaptador USB". `sceOpenPSID` devolve um valor sintético fixo da configuração, **nunca** um identificador do host. `sceDmac` (nome pendente) é implementado como cópia na memória guest, se a hipótese de memcpy se confirmar no SPIKE-RE-003 |
| Estados de erro | O jogo chama uma função de rede no fluxo offline sem semântica documentada → log + contador; se bloquear o fluxo, vira item P0 |
| Fallback | Nenhum "sucesso" fictício |
| Riscos | Inicialização de rede chamada incondicionalmente no boot; timeouts longos de conexão esperando tempo virtual |
| Testes | TEST-RT-014 |
| Critérios de aceite | Boot → menu → campanha sem travar; escolher a opção online no menu leva a erro tratado e retorno ao menu; contadores registrados |
| DoD | Cada NID `offline` com nome verificado e fonte da semântica |

---

## 9. 🖼️ Interface GE e Display (F-RT-6)

O conteúdo gráfico (decodificação de vértices, texturas, backend D3D12, widescreen) está em [05-graphics-and-widescreen](05-graphics-and-widescreen.md). A cadência está em [06-timing-and-60fps](06-timing-and-60fps.md). Este documento fixa só a interface HLE.

- **sceGe_user (15):**
  - 13 registrados no VCS (`vcs_profile.cpp:6497-6723`), incluindo `sceGeEdramGetSize` (`0x1F6752AD`), `sceGeEdramGetAddr` (`0xE47E40E4`) e `sceGeEdramSetAddrTranslation` (`0xB77905EA`), com nomes no core.
  - Ausentes: `0xB448EC0D` e `0x4C06E472`.
  - O processador de listas e o worker assíncrono vêm do VCS (`vcs_profile.cpp:991-1172, 3222-4852`).
  - Callbacks de sinal e de fim são entregues pelo scheduler (§4).
- **sceDisplay (7):**
  - 6 registrados (`vcs_profile.cpp:6805-6903`).
  - `wait_vblank` atende 4 NIDs (`:6903`, `:7156-7159`); dois deles, `0x984C27E7` e `0x46F186C3`, são importados pelo SOCOM.
  - Ausente: `0x7ED59BC4`.
  - **O patch de unlock de FPS do VCS (`vcs_profile.cpp:960-987`) é específico do VCS e não é portado.**
- **sceCtrl (2):** `sceCtrlSetSamplingMode` (`0x1F4011E6`) e `sceCtrlPeekBufferPositive` (`0x3A622550`) são a fronteira com a camada de ações de [07-input](07-input.md) (`effective_controller_buttons/analog`, `vcs_profile.cpp:1414-1450`).

---

## 10. 🔊 Áudio e vídeo (F-AUD-1, F-AUD-2)

### F-AUD-1 — Saída de áudio, SAS e Atrac3plus

| Campo | Conteúdo |
|---|---|
| Objetivo | Áudio fiel (efeitos, vozes, música), contínuo e sincronizado, sem alterar o tempo do jogo |
| Escopo | sceAudio (12), sceSasCore (19), sceAtrac3plus (11), sceAudioRouting (1); saída no host |
| Não objetivos | Áudio espacial, remasterização, mixagem nova |
| Evidência | VCS: sceAudio (`vcs_profile.cpp:7261-7481`) com fila e ancoragem de canal no tempo virtual (`:2444-2483`); mixer SAS com VAG/ADSR/ruído/reverb (`:1452-2150`) e HLE (`:7831-8144`); Atrac3plus (`:7498-7809`); saída waveOut 44,1 kHz estéreo (`audio_output.cpp:25-26, 200, 234`); resampler header-only (`audio_resampler.hpp`); FFmpeg 7.1 LGPL com decoders `atrac3p` e `h264` (`profiles/vcs/THIRD_PARTY.md`). SOCOM: `SOUNDS/VAGSTORE.ZAR` (164.974.592 B), `BNKSTORE.ZAR`, 52 `.BNK`, `SND0.AT3` (`RIFF`, música do XMB) |
| Dependências | SPIKE-AUD-001 (formatos e caminhos), SPIKE-AUD-002 (decodificação por arquivo × stream), §4 (threads de áudio), §11 (relógios) |
| Pontos de integração | Scheduler (bloqueio de saída por canal), relógio virtual, [06](06-timing-and-60fps.md) (60 FPS não pode acelerar o áudio), [11-packaging](11-packaging.md) (DLLs FFmpeg e licença) |
| Schema/API (proposta) | Manter waveOut no G3 (comprovado no VCS). Avaliar WASAPI em P1/P2 só com ganho medido de latência. Configuração: volume e dispositivo; sem mudanças de pitch |
| Estados de erro | Dispositivo ausente ou perdido → mudo com log e reabertura no hot-plug, sem travar threads guest; decoder falha → silêncio do trecho + log, nunca crash |
| Fallback | Saída nula com relógio de áudio emulado pelo tempo virtual, para que o jogo não bloqueie |
| Riscos | ATRAC3 (não plus) exigiria decoder adicional no FFmpeg, mudando o build e a revisão de licença; o reverb do SAS difere do hardware; underruns em hardware modesto (Core 7 150U) |
| Testes | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-005, TEST-AUD-006 |
| Critérios de aceite | 0 underruns audíveis em 30 min de gameplay; pitch e duração dentro da tolerância contra a referência (fixada antes da medição) |
| DoD | Fork com proveniência; decoders mínimos documentados; aviso LGPL e oferta de fonte planejados em [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) |

### F-AUD-2 — Vídeos PMF (sceMpeg)

| Campo | Conteúdo |
|---|---|
| Objetivo | Reproduzir os 5 vídeos (`MOVIES/COMMON`: `C0919_750_64`, `Credits`, `M0922_750_64`, `P0922_750_64`, `SA0922_750_64`, todos `PSMF0012`) com áudio sincronizado e aspecto preservado |
| Escopo | sceMpeg (26: 24 VCS e 2 ausentes, `0xA11C7026` e `0x4571CC64`), decodificação H.264 e do áudio do stream privado `0xBD` |
| Não objetivos | Upscaling por IA; substituição de vídeos (mod futuro em [09](09-modding.md)) |
| Evidência | VCS `vcs_profile.cpp:8180-8714`; `vcs_media_decoder.*` (`VideoStreamDecoder`, `PmfAudioDecoder`); mapeamento por arquivo `identify_pmf_source` (`vcs_profile.cpp:779`) |
| Dependências | SPIKE-AUD-002; FFmpeg (ADR-0008); política de aspecto do [05](05-graphics-and-widescreen.md) (barras, sem esticar) |
| Pontos de integração | Display (frames de vídeo para o framebuffer), relógio de áudio |
| Schema/API (proposta) | Sem API pública nova; flag de diagnóstico para logar pacotes e tempos |
| Estados de erro | Stream não reconhecido → log + término do vídeo como "fim" documentado, sem travar o fluxo |
| Fallback | Pular o vídeo (equivalente a pular pelo usuário) com log |
| Riscos | O SOCOM pode fornecer dados por buffer em vez de arquivo, o que quebraria o mapeamento do VCS |
| Testes | TEST-AUD-004 |
| Critérios de aceite | Os 5 vídeos reproduzem do início ao fim; offset A/V dentro da tolerância; contagem de quadros e duração iguais aos do arquivo |
| DoD | Decoder documentado; teste local registrado |

---

## 11. ⏱️ Relógios: tempo virtual, apresentação e áudio

O tratamento completo de 60 FPS está em [06-timing-and-60fps](06-timing-and-60fps.md). O HLE fixa três relógios separados:

| Relógio | Fonte | Quem consome | Regra |
|---|---|---|---|
| **Tempo virtual do jogo** | `virtual_time_us` (VCS `vcs_profile.cpp:958`), avançado por vblank e delays | `sceKernelGetSystemTime*`, `sceRtc*`, waits, timeouts e a ancoragem dos canais de áudio | Única base de tempo visível ao guest; **nunca** acelerado para corrigir áudio ou vídeo |
| **Tempo de apresentação** | Pacer no relógio do host (`limit_frame_rate`, `vcs_profile.cpp:4192-4244`) | Apresentação e vblank | Ritmo das apresentações; no modo original, sincronizado à cadência original |
| **Relógio de áudio** | Consumo de amostras pelo dispositivo | Saída de áudio | Deriva corrigida por ajuste fino do resampler, nunca alterando o tempo virtual |

`sceRtc` (`0xE7C27D1B`; o comentário no VCS indica a variante LocalTime de `sceRtcGetCurrentClock`, `vcs_profile.cpp:9006-9007`) retorna a data e hora do host. Isso não afeta a simulação.

---

## 12. 🛑 Deadlock e busy-wait (F-RT-7)

| Campo | Conteúdo |
|---|---|
| Objetivo | Toda parada por espera mútua ou polling infinito é detectada e reportada com contexto |
| Escopo | Watchdog do scheduler, detector de polling e integração com o hook de starvation do core |
| Não objetivos | "Resolver" esperas removendo-as globalmente (proibido em [06](06-timing-and-60fps.md)) |
| Evidência | Core: `set_runtime_starvation_hook` (`runtime.hpp:359-373`), `PSPRECOMP_STRICT_PC_PROGRESS`, `PSPRECOMP_HLE_HISTOGRAM` (`src/runtime.cpp:142, 1174`); VCS: `install_starvation_preemption` (`vcs_profile.cpp:9473`) |
| Dependências | §4; SPIKE-RE-007 |
| Pontos de integração | Diagnóstico (§13), relatório de crash |
| Schema/API (proposta) | **Deadlock:** todas as threads em espera, sem timer, vblank ou I/O pendente, por mais de N ms de host → relatório (threads, objetos de espera, PCs, último HLE) e `stop`, configurável para só alertar em sessões de pesquisa. **Busy-wait:** a mesma thread chama o mesmo HLE de consulta ≥ K vezes sem avanço do tempo virtual → alerta único com PC e NID. Mitigar só com semântica documentada por NID (por exemplo, a consulta vira ponto de yield ao scheduler) |
| Estados de erro | Falso positivo do detector → só alerta, sem `stop` |
| Fallback | Nenhum ajuste automático de tempo |
| Riscos | Thresholds mal calibrados; loops legítimos de espera ativa curta |
| Testes | TEST-RT-016 |
| Critérios de aceite | 60 min de gameplay sem deadlock; busy-waits catalogados com decisão |
| DoD | N e K configuráveis e documentados; relatório sem dados proprietários (sem dumps de memória por padrão) |

---

## 13. 🩺 Diagnóstico

- **Resumo de imports na inicialização:** contagem por classe (§3) e lista de NIDs `fatal` e `research`.
- **Histograma HLE:** chamadas por NID, classe e PC chamador, sob a flag (`PSPRECOMP_HLE_HISTOGRAM` já existe no core). É exportado para o diretório de logs do usuário ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)), nunca para a pasta do pacote.
- **Primeira chamada** de cada stub `offline` ou `research`: log com PC, thread e argumentos.
- **Relatório de parada:** motivo (`Missing HLE import`, PC não registrado, `unsupported`, deadlock), PC, thread, últimos N imports e versão, variante e hooks ativos. Segue o padrão do crash filter do VCS (`profiles/vcs/host/main.cpp:34-88`), com o destino trocado para `%LOCALAPPDATA%`.
- **Privacidade:** dumps de RAM e capturas só com flag explícita e sempre locais. Nenhum envio automático.
- **Variáveis de diagnóstico do core** que contêm endereços do VCS (`PSPRECOMP_WORLD_STREAM_*`, `_REQUEST_ALLOC_DIAG`, `_HEAP_DIAG`, `_FILE_OBJECT_*`; `src/runtime.cpp:546-550, 737-925, 992-1025`) **não devem ser usadas no SOCOM**. Fica documentado como lacuna do core a reportar.
- **Trace HLE implementado:**
  - `PSPRECOMP_HLE_TRACE=1` registra cada import com os argumentos, `$v0`, `ra` e a thread antes e depois da chamada (`t=antes->depois`);
  - `PSPRECOMP_HLE_TRACE_FILTER=WaitSema,PollSema,...` restringe a saída por substring do nome.

### 13.1 Correções de HLE comprovadas em execução (2026-10-05)

| Sintoma no jogo | Causa | Correção |
|---|---|---|
| `SCREAM: Unlock Voice Allocator request by thread that doesn't own it!`, seguido de `Sound System Tick locked out` até o fim da sessão (ao carregar a missão 1) | `sceKernelPollSema` devolvia `0x800201AE` (SEMA_OVF). O *try-lock* do alocador de vozes do SCREAM (`0x08AD8EBC`) compara com `0x800201AD` (SEMA_ZERO), constante lida no próprio binário, e considera adquirido qualquer outro valor. Duas threads passavam a "possuir" o alocador | `PollSema` devolve SEMA_ZERO. `SignalSema` separa ID desconhecido (`0x80020199`) de overflow (SEMA_OVF) |
| Vídeos de campanha congelados nos primeiros quadros (2026-10-06): o player gira em `sceDisplayGetVcount` + `sceMpegRingbufferAvailableSize` (laço em `0x0895E798`) esperando o vcount do próximo quadro | O laço inteiro roda dentro de uma unidade traduzida, sem despacho externo, e o relógio virtual (de onde vem o vcount) só avançava por despacho. Quando o decodificador ficava à frente do relógio, o vcount nunca chegava ao alvo | `sceDisplayGetVcount` consome 20 µs de tempo virtual por chamada, como `sceKernelCheckCallback` já fazia. Teste: 8 capturas em 12 s, todas diferentes, ~30 decodificações/s |
| Crash `Guest memory access ... 0xFB000000` ao iniciar o vídeo da campanha | `sceMpegAvcDecodeMode` era stub. O jogo pede `pixel_format=0` (5650, 16 bpp) e o `AvcDecode` escrevia 32 bpp, estourando o buffer | O modo é guardado por contexto e o `AvcDecode` converte para 5650/5551/4444/8888 |
| "No Memory Stick Duo" e travamento em "Checking for free space" | devctl lia os argumentos 5 e 6 da pilha (o ABI do PSP usa `$t0/$t1`); faltava o callback de inserção (`0x02415821`); `DelayThreadCB` não executava callbacks; `SIZES` estourava em 32 bits | Ver `host/socom_hle_missing.inc` e `query_savedata_sizes()` |
| Tela travada em SND_STREAM ("TIMED OUT WAITING FOR STREAM 0 TO STOP") | `ReferThreadStatus` com `waitType` errado | `psp_thread_wait_reason` (semáforo = 3 + `waitId`) |
| Áudio ATRAC3+ dos bancos ZAR com erro `0x80630002` | Os dados vêm da memória (sem arquivo) e o formato era detectado por heurística | Decodificação quadro a quadro em memória (FFmpeg `atrac3p`) e detecção por `format_tag == 0xFFFE` |

---

## 14. Origem do fork VCS (proveniência)

O fork usa a mesma licença MIT do kit. Cada arquivo copiado recebe um cabeçalho com a origem (`profiles/vcs/host/<arquivo>`, linhas, commit `f6e7d41`) e a lista do que foi removido ([ADR-0001](adr/ADR-0001-limite-core-perfil.md)).

| Componente | Origem (arquivo:linhas) | Destino proposto | Remover ou ajustar |
|---|---|---|---|
| SysMem, ThreadMan, Suspend, Utils | `vcs_profile.cpp:5360-6411` | `host/hle/kernel_*` | PCs do VCS, comentários "Stage" |
| Sentinelas thread/interrupção 0x0/0x4 | `vcs_profile.cpp:5353-5354` | `host/bootstrap` | — |
| Preempção por starvation | `vcs_profile.cpp:9473` | `host/hle/scheduler` | Thresholds parametrizados |
| sceCtrl | `vcs_profile.cpp:1414-1450, 6414-6495` | `host/input` | "Pulses" de script do VCS ficam só no modo teste |
| sceGe_user + processador de listas | `vcs_profile.cpp:991-1172, 3222-4852, 6497-6723` | `host/graphics` | Ver [05](05-graphics-and-widescreen.md) |
| sceDisplay / vblank / relógio virtual / pacer | `vcs_profile.cpp:958-978, 4192-4244, 6805-6903, 7156-7159` | `host/timing` | **Excluir** o patch de FPS `:960-987` |
| sceUtility savedata | `vcs_profile.cpp:2203-2290, 7163-7222` | `host/hle/savedata` | Destino → `%LOCALAPPDATA%`; gravação atômica |
| sceAudio + canais | `vcs_profile.cpp:2444-2483, 7261-7481`; `audio_output.*`; `audio_resampler.hpp` | `host/audio` | — |
| sceSasCore (mixer + HLE) | `vcs_profile.cpp:1452-2150, 7831-8144` | `host/audio/sas` | — |
| sceAtrac3plus | `vcs_profile.cpp:7498-7809`; `vcs_media_decoder.*` | `host/audio/atrac` | Revisar o mapeamento por arquivo (SPIKE-AUD-002) |
| sceMpeg / PMF | `vcs_profile.cpp:779, 867, 8180-8714`; `vcs_media_decoder.*` | `host/audio/media` | Exigência de `LOGO.PMF`/`TITLES.PMF` do VCS **não** se aplica |
| scePower, sceUmdUser, LoadExec | `vcs_profile.cpp:8162-8178` | `host/hle` | — |
| ModuleMgr | `vcs_profile.cpp:8725-8770` | `host/hle/modules` | Allowlist por manifesto (§6) |
| IoFileMgr + UMD raw | `vcs_profile.cpp:8776-9301` (`sce_lbn` `:9095-9110`) | `host/hle/io` | **Excluir** IO handoff do VCS (`:461-490`) e o world-stream `0x08E91200` |
| sceRtc | `vcs_profile.cpp:8976-9020` | `host/hle/rtc` | — |
| sceWlanDrv | `vcs_profile.cpp:7827-7828` | `host/hle/net_offline` | — |
| Log e crash | `vcs_runtime_log.*`; `main.cpp:34-88` | `host/diagnostics` | Destino → `%LOCALAPPDATA%`; nomes `SOCOM-FTB` |
| Autotestes | `vcs_profile.cpp:9504+` (`run_profile_self_tests`) | `tests/` | Reescrever sem PCs do VCS |
| **Não portar** | `InterruptManager` (`:6739-6799`), overrides de endereço do `install_profile` (`:5355-5359`), fast paths de colisão/VFPU/deflate/sprintf, draw distance, Project2DFX, CloudWorks | — | O SOCOM não importa InterruptManager; o resto é específico do VCS |

---

## 15. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-RT-008 | Cada um dos 258 imports tem classe de suporte declarada (§3); nenhum `fatal` ou `research` é alcançado no caminho validado do gate | P0 | G2–G3 |
| REQ-RT-009 | Threads, prioridades, semáforos, event flags, callbacks, delays e system time seguem a semântica documentada, com testes isolados | P0 | G2 |
| REQ-RT-010 | Os dados originais são acessados só para leitura via game root resolvido; caminhos com escape são recusados; nenhuma escrita em `disc0:`/`umd0:` | P0 | G2 |
| REQ-RT-011 | Módulos dinâmicos são atendidos só pela allowlist da variante; módulo desconhecido produz parada diagnosticada | P0 | G2 |
| REQ-RT-012 | Savedata gravado em `%LOCALAPPDATA%\SOCOM-FTB\<variant>\saves`, com gravação atômica, 1 backup e recuperação | P0 | G3 |
| REQ-RT-013 | Rede e USB respondem em modo offline coerente (sem simular conexão); stubs identificáveis e contados | P0 | G2 |
| REQ-RT-014 | Política de stubs: classes `implemented`/`offline`/`research`/`fatal`; `research` só sob flag e reprova gate se alcançado | P0 | G2 |
| REQ-RT-015 | Diagnóstico: resumo de imports, histograma HLE, relatório de parada, detector de deadlock e busy-wait; sem dados proprietários em relatórios | P0 | G2 |
| REQ-RT-016 | Tempo virtual, tempo de apresentação e relógio de áudio separados; o guest só vê o tempo virtual | P0 | G2–G3 |
| REQ-RT-017 | O fluxo de save completo (§7) funciona após reiniciar o aplicativo | P0 | G3 |
| REQ-AUD-001 | Saída de áudio contínua, sem underruns audíveis em gameplay; dispositivo perdido não trava o jogo | P0 | G3 |
| REQ-AUD-002 | Mixer SAS fiel (VAG, ADSR, ruído, reverb) dentro de tolerância definida contra a referência | P0 | G3 |
| REQ-AUD-003 | Atrac3plus decodificado com duração e pitch corretos, seja qual for a origem dos dados (SPIKE-AUD-001) | P0 | G3 |
| REQ-AUD-004 | Os 5 vídeos PMF reproduzem com áudio sincronizado e aspecto preservado (política do [05](05-graphics-and-widescreen.md)) | P0 | G3 |
| REQ-AUD-005 | Pitch, duração e continuidade preservados também nos modos de 60 FPS | P1 | G5 |
| REQ-AUD-006 | Decoders de mídia com licença compatível: FFmpeg dinâmico LGPL, decoders mínimos, aviso e oferta de fonte | P0 | G3, G7 |

## 16. Testes

| ID | Teste | Tipo | Gate |
|---|---|---|---|
| TEST-RT-008 | Boot até o menu: 0 imports `fatal`/`research` executados, 0 PCs não registrados; resumo e histograma salvos no diretório de logs | local (exige o jogo) | G2 |
| TEST-RT-009 | Semântica de threads: semáforo, event flag (modos AND/OR/clear), callback em wait `CB`, delay, wait-end, prioridade e timeout | público (fixture sintética) | G2 |
| TEST-RT-010 | Resolvedor de caminhos: `..`, caminho absoluto do host, drive letter, separadores, maiúsculas e minúsculas, escrita em `disc0:` recusada | público (fixture sintética) | G2 |
| TEST-RT-011 | ModuleMgr: as 7 cargas da allowlist retornam UID e são logadas; caminho fora da lista ou SHA divergente → parada diagnosticada | local (exige o jogo) + público (allowlist sintética) | G2 |
| TEST-RT-012 | Savedata: gravação atômica; falha injetada no meio preserva o anterior; leitura com primário corrompido usa `.bak` | público (fixture sintética) | G3 |
| TEST-RT-013 | Fluxo de save completo do §7, incluindo kill durante a gravação | local (exige o jogo) | G3 |
| TEST-RT-014 | Offline: boot → menu → campanha sem travar; a opção online leva a erro tratado; contadores de rede/USB registrados | local (exige o jogo) | G2–G3 |
| TEST-RT-015 | Política de stubs: um stub `research` chamado incrementa o contador e reprova a verificação de gate; um `offline` não reprova | público (fixture sintética) | G2 |
| TEST-RT-016 | Estabilidade: 60 min de gameplay com watchdog ativo; 0 deadlocks; busy-waits catalogados | local (exige o jogo) | G3, G7 |
| TEST-RT-017 | Integridade: SHA-256 da ISO e da árvore GAME_WORK_ROOT iguais antes e depois de uma sessão de jogo | local (exige o jogo) | G2+ |
| TEST-AUD-001 | Resampler: invariância por chunk, taxa unitária, mono → estéreo (port de `profiles/vcs/tests/audio_resampler_tests.cpp`) | público (fixture sintética) | G2 |
| TEST-AUD-002 | Mixer SAS com VAG sintético: envelope ADSR, loop e pitch contra a saída esperada, dentro da tolerância | público (fixture sintética) | G3 |
| TEST-AUD-003 | Atrac3plus: duração e pitch do áudio decodificado contra a referência registrada | local (exige o jogo) | G3 |
| TEST-AUD-004 | PMF: os 5 vídeos tocam até o fim; offset A/V, quadros e duração dentro da tolerância | local (exige o jogo) | G3 |
| TEST-AUD-005 | 30 min de gameplay: contagem de underruns da saída = 0 (ou ≤ limiar fixado antes) | local (exige o jogo) | G3 |
| TEST-AUD-006 | Hot-plug e perda do dispositivo de áudio: o jogo continua, o áudio volta ao reconectar e as threads guest não bloqueiam | local (exige o jogo) | G3 |

## 17. Pesquisas específicas deste documento

- **SPIKE-RE-008 — Rede e USB no fluxo offline.**
  - Método: logar todas as chamadas de rede e USB do boot ao fim da missão 1 e na entrada e saída do menu online.
  - Saída: lista NID → contexto → semântica `offline` exigida.
  - Critério: o fluxo offline completo não chama nada `fatal`.
  - Gate: G2.
- **SPIKE-RE-009 — Parâmetros de sistema e diálogos do sceUtility.**
  - Método: logar parâmetros consultados e diálogos abertos (savedata, netconf, outros) no boot, no menu e no save.
  - Saída: tabela parâmetro → valor padrão → origem na configuração.
  - Critério: todos os parâmetros consultados têm valor documentado.
  - Gate: G2–G3.
- Também se aplicam: SPIKE-RE-003, SPIKE-RE-004, SPIKE-RE-007, SPIKE-AUD-001 e SPIKE-AUD-002, em [03-reverse-engineering](03-reverse-engineering.md) §12.

## 18. Riscos principais

| Risco | Impacto | Mitigação |
|---|---|---|
| Semântica do VCS ajustada a hábitos do VCS | Bugs sutis no SOCOM (ordem de threads, status de diálogos) | Revisar cada NID do fork contra a documentação; testes públicos por serviço |
| 107 NIDs sem nome | HLE bloqueado | SPIKE-RE-003 com verificação SHA-1 (método validado 88/88) |
| Rede inicializada no boot | Travamento antes do menu | SPIKE-RE-008 cedo em G2; classe `offline` com fonte |
| ATRAC3 (não plus) ou formato inesperado | Rebuild do FFmpeg e revisão de licença | SPIKE-AUD-001 antes de G3 |
| Save em diretório errado ou não atômico | Perda de progresso | ADR-0011 + TEST-RT-012/013 |
| Hardware de referência modesto (Core 7 150U) | Underruns e stutter | Medir em G3; ajuste do prebuffer documentado (chaves `[Audio]` do INI do VCS como referência) |

---

## Anexo A — Tabela completa dos 258 imports

Gerada em 2026-10-05 por leitura somente leitura do `BOOT.BIN` dentro da ISO (seções `.lib.stub` e `.rodata.sceNid`) e cruzada com o kit.

**Colunas**
- **Stub (rel.):** endereço do stub relativo à base do módulo. O endereço em runtime é `load_base + rel` e será confirmado pelo `_imports.csv` do EXP-001.
- **Nome no kit:** só o que está literalmente em `src/nid_registry.cpp` ou `configs/nids.csv`.
- **Core:** `nome+csv`, `nome` ou —.
- **VCS:** linha do `register_hle` em `profiles/vcs/host/vcs_profile.cpp`, se houver.
- **Plano:** destino proposto.

### IoFileMgrForUser — 16 imports · attr `0x4001` · vcs-registrado 10 · core-nome 1 · ausente 5

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x6A638D83` | `0x3EE0DC` | `sceIoRead` | nome+csv | :9301 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x42EC03AC` | `0x3EE0E4` | `sceIoWrite` | nome+csv | — | core-nome | Implementar (G2) |
| `0x27EB27B8` | `0x3EE0EC` | `sceIoLseek` | nome+csv | :9182 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x779103A0` | `0x3EE0F4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x54F5FB11` | `0x3EE0FC` | `sceIoDevctl` | nome+csv | :8776 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x810C4BC3` | `0x3EE104` | `sceIoClose` | nome+csv | :9290 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x109F50BC` | `0x3EE10C` | `sceIoOpen` | nome+csv | :9086 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x3251EA56` | `0x3EE114` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xA0B5A7C2` | `0x3EE11C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xE23EEC33` | `0x3EE124` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xB29DDF9C` | `0x3EE12C` | `sceIoDopen` | nome+csv | :8834 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xE3EB004C` | `0x3EE134` | `sceIoDread` | nome+csv | :8854 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xEB092469` | `0x3EE13C` | `sceIoDclose` | nome+csv | :8891 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xACE946E8` | `0x3EE144` | `sceIoGetstat` | nome+csv | :9037 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x35DBD746` | `0x3EE14C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xB293727F` | `0x3EE154` | `sceIoChangeAsyncPriority` | nome+csv | :8832 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### ModuleMgrForUser — 7 imports · attr `0x4001` · vcs-registrado 3 · core-nome 0 · ausente 4

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xF0A26395` | `0x3EE0A4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xD8B73127` | `0x3EE0AC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xD1FF982A` | `0x3EE0B4` | a confirmar (SPIKE-RE-003) | — | :8757 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x2E0911AA` | `0x3EE0BC` | a confirmar (SPIKE-RE-003) | — | :8770 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xD675EBB8` | `0x3EE0C4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x977DE386` | `0x3EE0CC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x50F0C1EC` | `0x3EE0D4` | a confirmar (SPIKE-RE-003) | — | :8740 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### StdioForUser — 3 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 3

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x172D316E` | `0x3EE08C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xA6BAB2E9` | `0x3EE094` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xF78BA90A` | `0x3EE09C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |

### SysMemUserForUser — 6 imports · attr `0x4000` · vcs-registrado 5 · core-nome 1 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x237DBD4F` | `0x3EE05C` | `sceKernelAllocPartitionMemory` | nome+csv | :5380 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xB6D61D02` | `0x3EE064` | `sceKernelFreePartitionMemory` | nome+csv | :5412 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x9D9A5BA1` | `0x3EE06C` | `sceKernelGetBlockHeadAddr` | nome+csv | :5405 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x7591C7DB` | `0x3EE074` | `sceKernelSetCompiledSdkVersion` | nome+csv | :5360 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xF77D77CB` | `0x3EE07C` | `sceKernelSetCompilerVersion` | nome+csv | :5365 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x13A5ABEF` | `0x3EE084` | `sceKernelPrintf` | nome+csv | — | core-nome | Implementar (G2) |

### ThreadManForUser — 35 imports · attr `0x4001` · vcs-registrado 29 · core-nome 0 · ausente 6

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x446D8DE6` | `0x3EDF44` | `sceKernelCreateThread` | nome+csv | :5428 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xF475845D` | `0x3EDF4C` | `sceKernelStartThread` | nome+csv | :5474 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xAA73C935` | `0x3EDF54` | a confirmar (SPIKE-RE-003) | — | :5868 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x293B45B8` | `0x3EDF5C` | `sceKernelGetThreadId` | nome+csv | :5688 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xCEADEB47` | `0x3EDF64` | `sceKernelDelayThread` | nome+csv | :5910 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x68DA9E36` | `0x3EDF6C` | `sceKernelDelayThreadCB` | nome+csv | :5911 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xE81CAF8F` | `0x3EDF74` | `sceKernelCreateCallback` | nome+csv | :5913 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x369ED59D` | `0x3EDF7C` | `sceKernelGetSystemTimeLow` | nome | :5810 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x349D6D6C` | `0x3EDF84` | a confirmar (SPIKE-RE-003) | — | :5927 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x9FA03CD3` | `0x3EDF8C` | a confirmar (SPIKE-RE-003) | — | :5586 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x809CE29B` | `0x3EDF94` | `sceKernelExitDeleteThread` | nome+csv | :5546 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x616403BA` | `0x3EDF9C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x383F7BCC` | `0x3EDFA4` | a confirmar (SPIKE-RE-003) | — | :5551 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x3AD58B8C` | `0x3EDFAC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x27E22EC2` | `0x3EDFB4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x17C1684E` | `0x3EDFBC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x94416130` | `0x3EDFC4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x278C0DF5` | `0x3EDFCC` | `sceKernelWaitThreadEnd` | nome+csv | :5881 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xD6DA4BA1` | `0x3EDFD4` | `sceKernelCreateSema` | nome+csv | :5967 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x28B6489C` | `0x3EDFDC` | `sceKernelDeleteSema` | nome+csv | :5980 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x3F53E640` | `0x3EDFE4` | `sceKernelSignalSema` | nome+csv | :5996 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x4E3A1105` | `0x3EDFEC` | `sceKernelWaitSema` | nome+csv | :6039 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x6D212BAC` | `0x3EDFF4` | a confirmar (SPIKE-RE-003) | — | :6040 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x58B1F937` | `0x3EDFFC` | a confirmar (SPIKE-RE-003) | — | :6041 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x55C20A00` | `0x3EE004` | `sceKernelCreateEventFlag` | nome | :6058 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xEF9E4C70` | `0x3EE00C` | `sceKernelDeleteEventFlag` | nome | :6073 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x1FB15A32` | `0x3EE014` | `sceKernelSetEventFlag` | nome | :6089 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x812346E4` | `0x3EE01C` | `sceKernelClearEventFlag` | nome | :6126 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x402FCF22` | `0x3EE024` | `sceKernelWaitEventFlag` | nome | :6174 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x30FD48F0` | `0x3EE02C` | `sceKernelPollEventFlag` | nome | :6176 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xA66B0120` | `0x3EE034` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xEDBA5844` | `0x3EE03C` | `sceKernelDeleteCallback` | nome+csv | :5921 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xBA6B92E2` | `0x3EE044` | `sceKernelSysClock2USec` | nome | :5761 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xDB738F35` | `0x3EE04C` | `sceKernelGetSystemTime` | nome | :5790 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x82BC5777` | `0x3EE054` | `sceKernelGetSystemTimeWide` | nome | :5803 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### UtilsForUser — 4 imports · attr `0x4001` · vcs-registrado 1 · core-nome 0 · ausente 3

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x91E4F6A7` | `0x3EDF24` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x27CC57F0` | `0x3EDF2C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x71EC4271` | `0x3EDF34` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x79D1C3FA` | `0x3EDF3C` | `sceKernelDcacheWritebackAll` | nome | :6399 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceSuspendForUser — 5 imports · attr `0x4000` · vcs-registrado 5 · core-nome 0 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x090CCB3F` | `0x3EDEFC` | `sceKernelPowerTick` | nome | :6377 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xEADB1BD7` | `0x3EDF04` | `sceKernelPowerLock` | nome | :6369 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x3AEE7261` | `0x3EDF0C` | `sceKernelPowerUnlock` | nome | :6373 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xA14F40B2` | `0x3EDF14` | `sceKernelVolatileMemTryLock` | nome | :6355 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xA569E425` | `0x3EDF1C` | `sceKernelVolatileMemUnlock` | nome | :6356 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceAudio — 12 imports · attr `0x4001` · vcs-registrado 9 · core-nome 0 · ausente 3

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x5EC81C55` | `0x3EDE9C` | a confirmar (SPIKE-RE-003) | — | :7261 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x136CAF51` | `0x3EDEA4` | a confirmar (SPIKE-RE-003) | — | :7369 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xE2D56B2D` | `0x3EDEAC` | a confirmar (SPIKE-RE-003) | — | :7365 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x13F592BC` | `0x3EDEB4` | a confirmar (SPIKE-RE-003) | — | :7367 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x6FC46853` | `0x3EDEBC` | a confirmar (SPIKE-RE-003) | — | :7264 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xB011922F` | `0x3EDEC4` | a confirmar (SPIKE-RE-003) | — | :7274 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xCB2E439E` | `0x3EDECC` | a confirmar (SPIKE-RE-003) | — | :7281 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x95FD0C2D` | `0x3EDED4` | a confirmar (SPIKE-RE-003) | — | :7294 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xB7E1D8E7` | `0x3EDEDC` | a confirmar (SPIKE-RE-003) | — | :7305 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x6D4BEC68` | `0x3EDEE4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0x87B2E651` | `0x3EDEEC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0xE926D3FB` | `0x3EDEF4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |

### sceSasCore — 19 imports · attr `0x4009` · vcs-registrado 19 · core-nome 0 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xA3589D81` | `0x3EDE04` | a confirmar (SPIKE-RE-003) | — | :8128 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x50A14DFC` | `0x3EDE0C` | a confirmar (SPIKE-RE-003) | — | :8144 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x68A46B95` | `0x3EDE14` | a confirmar (SPIKE-RE-003) | — | :8073 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x440CA7D8` | `0x3EDE1C` | a confirmar (SPIKE-RE-003) | — | :7922 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xAD84D37F` | `0x3EDE24` | a confirmar (SPIKE-RE-003) | — | :7910 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x99944089` | `0x3EDE2C` | a confirmar (SPIKE-RE-003) | — | :7868 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xB7660A23` | `0x3EDE34` | a confirmar (SPIKE-RE-003) | — | :7895 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x019B25EB` | `0x3EDE3C` | a confirmar (SPIKE-RE-003) | — | :7945 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x9EC3676A` | `0x3EDE44` | a confirmar (SPIKE-RE-003) | — | :7964 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x5F9529F6` | `0x3EDE4C` | a confirmar (SPIKE-RE-003) | — | :7988 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x74AE582A` | `0x3EDE54` | a confirmar (SPIKE-RE-003) | — | :8082 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xCBCD4F79` | `0x3EDE5C` | a confirmar (SPIKE-RE-003) | — | :7997 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x42778A9F` | `0x3EDE64` | a confirmar (SPIKE-RE-003) | — | :7831 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xA0CF2FA4` | `0x3EDE6C` | a confirmar (SPIKE-RE-003) | — | :8032 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x76F01ACA` | `0x3EDE74` | a confirmar (SPIKE-RE-003) | — | :8010 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xF983B186` | `0x3EDE7C` | a confirmar (SPIKE-RE-003) | — | :8122 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xD5A229C9` | `0x3EDE84` | a confirmar (SPIKE-RE-003) | — | :8113 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x33D4AB37` | `0x3EDE8C` | a confirmar (SPIKE-RE-003) | — | :8089 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x267A6DD2` | `0x3EDE94` | a confirmar (SPIKE-RE-003) | — | :8103 | vcs-registrado | Fork VCS + revisão de semântica (G3) |

### sceWlanDrv — 2 imports · attr `0x4001` · vcs-registrado 1 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xD7763699` | `0x3EDDF4` | a confirmar (SPIKE-RE-003) | — | :7828 | vcs-registrado | Fork VCS, classe `offline` (G2) |
| `0x0C622081` | `0x3EDDFC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNet — 4 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 4

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x39AF39A6` | `0x3EDDD4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x281928A9` | `0x3EDDDC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x89360950` | `0x3EDDE4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x0BF0A3AE` | `0x3EDDEC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNetInet — 22 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 22

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x17943399` | `0x3EDD24` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xA9ED66B9` | `0x3EDD2C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xDB094E1B` | `0x3EDD34` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x1A33F9AE` | `0x3EDD3C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x8D7284EA` | `0x3EDD44` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x410B34AA` | `0x3EDD4C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x162E6FD5` | `0x3EDD54` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x4A114C7C` | `0x3EDD5C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xD10A1A7A` | `0x3EDD64` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xFAABB1DD` | `0x3EDD6C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xCDA85C99` | `0x3EDD74` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xC91142E4` | `0x3EDD7C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x5BE8D595` | `0x3EDD84` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x7AA671BC` | `0x3EDD8C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x05038FC7` | `0x3EDD94` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x774E36F4` | `0x3EDD9C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x2FE71FE7` | `0x3EDDA4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x4CFE4E56` | `0x3EDDAC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x8B7B220F` | `0x3EDDB4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xFBABE411` | `0x3EDDBC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xB75D5B0A` | `0x3EDDC4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x1BDF5D13` | `0x3EDDCC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNetApctl — 7 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 7

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xE2F91F9B` | `0x3EDCEC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xB3EDD0EC` | `0x3EDCF4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x2BEFDF23` | `0x3EDCFC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x8ABADD51` | `0x3EDD04` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x5963991B` | `0x3EDD0C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x24FE91A1` | `0x3EDD14` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x5DEAC81B` | `0x3EDD1C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNetAdhoc — 7 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 7

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xE1D621D7` | `0x3EDCB4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xA62C6F57` | `0x3EDCBC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x6F92741B` | `0x3EDCC4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xABED3790` | `0x3EDCCC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xDFE53E03` | `0x3EDCD4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x7F27BB5E` | `0x3EDCDC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xC7C1FC57` | `0x3EDCE4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNetAdhocctl — 6 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 6

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xE26F226E` | `0x3EDC84` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x9D689E13` | `0x3EDC8C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x0AD043ED` | `0x3EDC94` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x34401D65` | `0x3EDC9C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x20B317A0` | `0x3EDCA4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x6402490B` | `0x3EDCAC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceNetResolver — 5 imports · attr `0x0009` · vcs-registrado 0 · core-nome 0 · ausente 5

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xF3370E61` | `0x3EDC5C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x6138194A` | `0x3EDC64` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x244172AF` | `0x3EDC6C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x94523E09` | `0x3EDC74` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x224C5F44` | `0x3EDC7C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

### sceUtility — 12 imports · attr `0x4001` · vcs-registrado 4 · core-nome 0 · ausente 8

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x4DB1E739` | `0x3EDBFC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0xF88155F6` | `0x3EDC04` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x91E70E35` | `0x3EDC0C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x6332AA39` | `0x3EDC14` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x50C4CD57` | `0x3EDC1C` | a confirmar (SPIKE-RE-003) | — | :7163 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x9790B33C` | `0x3EDC24` | a confirmar (SPIKE-RE-003) | — | :7222 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xD4B95FFB` | `0x3EDC2C` | a confirmar (SPIKE-RE-003) | — | :7190 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x8874DBE0` | `0x3EDC34` | a confirmar (SPIKE-RE-003) | — | :7210 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xA5DA2406` | `0x3EDC3C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x34B78343` | `0x3EDC44` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x1579A159` | `0x3EDC4C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |
| `0x64D50C56` | `0x3EDC54` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2/G3) |

### sceMpeg — 26 imports · attr `0x0009` · vcs-registrado 24 · core-nome 0 · ausente 2

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x21FF80E4` | `0x3EDB2C` | a confirmar (SPIKE-RE-003) | — | :8273 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x611E9E11` | `0x3EDB34` | a confirmar (SPIKE-RE-003) | — | :8324 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x682A619B` | `0x3EDB3C` | a confirmar (SPIKE-RE-003) | — | :8180 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x874624D6` | `0x3EDB44` | a confirmar (SPIKE-RE-003) | — | :8182 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xC132E22F` | `0x3EDB4C` | a confirmar (SPIKE-RE-003) | — | :8194 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xD8C5F121` | `0x3EDB54` | a confirmar (SPIKE-RE-003) | — | :8234 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x606A4649` | `0x3EDB5C` | a confirmar (SPIKE-RE-003) | — | :8691 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x42560F23` | `0x3EDB64` | a confirmar (SPIKE-RE-003) | — | :8344 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x591A4AA2` | `0x3EDB6C` | a confirmar (SPIKE-RE-003) | — | :8359 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xA780CF7E` | `0x3EDB74` | a confirmar (SPIKE-RE-003) | — | :8387 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xCEB870B1` | `0x3EDB7C` | a confirmar (SPIKE-RE-003) | — | :8401 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xF8DCB679` | `0x3EDB84` | a confirmar (SPIKE-RE-003) | — | :8433 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x167AFD9E` | `0x3EDB8C` | a confirmar (SPIKE-RE-003) | — | :8414 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xFE246728` | `0x3EDB94` | a confirmar (SPIKE-RE-003) | — | :8606 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xE1CE83A7` | `0x3EDB9C` | a confirmar (SPIKE-RE-003) | — | :8571 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x707B7629` | `0x3EDBA4` | a confirmar (SPIKE-RE-003) | — | :8369 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x0E3C2E9D` | `0x3EDBAC` | a confirmar (SPIKE-RE-003) | — | :8486 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xA11C7026` | `0x3EDBB4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0x740FCCD1` | `0x3EDBBC` | a confirmar (SPIKE-RE-003) | — | :8547 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x4571CC64` | `0x3EDBC4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0x800C44DF` | `0x3EDBCC` | a confirmar (SPIKE-RE-003) | — | :8445 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xD7A29F46` | `0x3EDBD4` | a confirmar (SPIKE-RE-003) | — | :8184 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x37295ED8` | `0x3EDBDC` | a confirmar (SPIKE-RE-003) | — | :8200 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x13407F13` | `0x3EDBE4` | a confirmar (SPIKE-RE-003) | — | :8714 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xB240A59E` | `0x3EDBEC` | a confirmar (SPIKE-RE-003) | — | :8641 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xB5F6DC87` | `0x3EDBF4` | a confirmar (SPIKE-RE-003) | — | :8682 | vcs-registrado | Fork VCS + revisão de semântica (G3) |

### sceUmdUser — 8 imports · attr `0x4001` · vcs-registrado 6 · core-nome 0 · ausente 2

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x46EBB729` | `0x3EDAEC` | `sceUmdCheckMedium` | nome+csv | :8170 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xC6183D47` | `0x3EDAF4` | `sceUmdActivate` | nome+csv | :8176 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xE83742BA` | `0x3EDAFC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x8EF08FCE` | `0x3EDB04` | `sceUmdWaitDriveStat` | nome+csv | :8174 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x6AF9B50A` | `0x3EDB0C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x6B4A146C` | `0x3EDB14` | `sceUmdGetDriveStat` | nome+csv | :8172 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xAEE7404D` | `0x3EDB1C` | `sceUmdRegisterUMDCallBack` | nome+csv | :8166 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xBD2BDE07` | `0x3EDB24` | `sceUmdUnRegisterUMDCallBack` | nome+csv | :8168 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceDmac — 1 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x617F3FE6` | `0x3EDAE4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |

### sceRtc — 1 imports · attr `0x4001` · vcs-registrado 1 · core-nome 0 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xE7C27D1B` | `0x3EDADC` | a confirmar (SPIKE-RE-003) | — | :9007 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceAtrac3plus — 11 imports · attr `0x0009` · vcs-registrado 8 · core-nome 0 · ausente 3

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x61EB33F5` | `0x3EDA84` | a confirmar (SPIKE-RE-003) | — | :7542 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x7A20E7AF` | `0x3EDA8C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0x6A8C3CD5` | `0x3EDA94` | a confirmar (SPIKE-RE-003) | — | :7594 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x9AE849A7` | `0x3EDA9C` | a confirmar (SPIKE-RE-003) | — | :7717 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x5D268707` | `0x3EDAA4` | a confirmar (SPIKE-RE-003) | — | :7551 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x7DB31251` | `0x3EDAAC` | a confirmar (SPIKE-RE-003) | — | :7576 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x83E85EA0` | `0x3EDAB4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0xA2BBA8BE` | `0x3EDABC` | a confirmar (SPIKE-RE-003) | — | :7737 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0x36FAABFB` | `0x3EDAC4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |
| `0x868120B5` | `0x3EDACC` | a confirmar (SPIKE-RE-003) | — | :7770 | vcs-registrado | Fork VCS + revisão de semântica (G3) |
| `0xE88F759B` | `0x3EDAD4` | a confirmar (SPIKE-RE-003) | — | :7778 | vcs-registrado | Fork VCS + revisão de semântica (G3) |

### sceAudioRouting — 1 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x36FD8AA9` | `0x3EDA7C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G3) |

### sceImpose — 1 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x8C943191` | `0x3EDA74` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |

### sceOpenPSID — 1 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xC69BEBCE` | `0x3EDA6C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |

### scePower — 2 imports · attr `0x4001` · vcs-registrado 2 · core-nome 0 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x04B7766E` | `0x3EDA5C` | a confirmar (SPIKE-RE-003) | — | :8162 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xDFA8BAF8` | `0x3EDA64` | a confirmar (SPIKE-RE-003) | — | :8164 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### Kernel_Library — 3 imports · attr `0x0001` · vcs-registrado 0 · core-nome 0 · ausente 3

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x092968F4` | `0x3EDA44` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x5F10D406` | `0x3EDA4C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xB55249D2` | `0x3EDA54` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |

### LoadExecForUser — 3 imports · attr `0x4001` · vcs-registrado 1 · core-nome 0 · ausente 2

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xBD2F1094` | `0x3EDA2C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x05572A5F` | `0x3EDA34` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x4AC57943` | `0x3EDA3C` | `sceKernelRegisterExitCallback` | nome+csv | :8178 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceCtrl — 2 imports · attr `0x4001` · vcs-registrado 2 · core-nome 0 · ausente 0

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x1F4011E6` | `0x3EDA1C` | `sceCtrlSetSamplingMode` | nome | :6429 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x3A622550` | `0x3EDA24` | `sceCtrlPeekBufferPositive` | nome | :6475 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceDisplay — 7 imports · attr `0x4001` · vcs-registrado 6 · core-nome 0 · ausente 1

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x0E20F177` | `0x3ED9E4` | a confirmar (SPIKE-RE-003) | — | :6805 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xDBA6C4C4` | `0x3ED9EC` | a confirmar (SPIKE-RE-003) | — | :6885 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x7ED59BC4` | `0x3ED9F4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x289D82FE` | `0x3ED9FC` | a confirmar (SPIKE-RE-003) | — | :6838 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x9C6EAAD7` | `0x3EDA04` | a confirmar (SPIKE-RE-003) | — | :6890 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x984C27E7` | `0x3EDA0C` | a confirmar (SPIKE-RE-003) | — | :7158 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x46F186C3` | `0x3EDA14` | a confirmar (SPIKE-RE-003) | — | :7159 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceGe_user — 15 imports · attr `0x4001` · vcs-registrado 13 · core-nome 0 · ausente 2

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0x1F6752AD` | `0x3ED96C` | `sceGeEdramGetSize` | nome | :6501 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xE47E40E4` | `0x3ED974` | `sceGeEdramGetAddr` | nome | :6497 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xB77905EA` | `0x3ED97C` | `sceGeEdramSetAddrTranslation` | nome | :6505 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xDC93CFEF` | `0x3ED984` | a confirmar (SPIKE-RE-003) | — | :6704 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x438A385A` | `0x3ED98C` | a confirmar (SPIKE-RE-003) | — | :6710 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x0BF608FB` | `0x3ED994` | a confirmar (SPIKE-RE-003) | — | :6723 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xAB49E76A` | `0x3ED99C` | a confirmar (SPIKE-RE-003) | — | :6549 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x1C0D95A6` | `0x3ED9A4` | a confirmar (SPIKE-RE-003) | — | :6553 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xE0D68148` | `0x3ED9AC` | a confirmar (SPIKE-RE-003) | — | :6599 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x03444EB4` | `0x3ED9B4` | a confirmar (SPIKE-RE-003) | — | :6649 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xB287BD61` | `0x3ED9BC` | a confirmar (SPIKE-RE-003) | — | :6676 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0xB448EC0D` | `0x3ED9C4` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0x4C06E472` | `0x3ED9CC` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | Implementar após SPIKE-RE-003 (G2) |
| `0xA4FC06A4` | `0x3ED9D4` | a confirmar (SPIKE-RE-003) | — | :6519 | vcs-registrado | Fork VCS + revisão de semântica (G2) |
| `0x05DB22CE` | `0x3ED9DC` | a confirmar (SPIKE-RE-003) | — | :6542 | vcs-registrado | Fork VCS + revisão de semântica (G2) |

### sceUsb — 4 imports · attr `0x4001` · vcs-registrado 0 · core-nome 0 · ausente 4

| NID | Stub (rel.) | Nome no kit | Core | VCS (`vcs_profile.cpp`) | Estado | Plano (gate) |
|---|---|---|---|---|---|---|
| `0xAE5DE6AF` | `0x3ED94C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xC2464FA0` | `0x3ED954` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0x586DB82C` | `0x3ED95C` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |
| `0xC572A9C8` | `0x3ED964` | a confirmar (SPIKE-RE-003) | — | — | **ausente** | `offline` após SPIKE-RE-003/008 (G2) |

**Totais verificados pelo script:** 258 imports em 32 bibliotecas · vcs-registrado 149 · core-nome 2 · ausente 107.

