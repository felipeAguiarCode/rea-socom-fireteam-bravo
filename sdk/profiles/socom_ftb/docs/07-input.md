# 🖱️ 07 — Input: teclado, mouse e XInput

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [02-architecture](02-architecture.md) · [03-reverse-engineering](03-reverse-engineering.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [06-timing-and-60fps](06-timing-and-60fps.md) · [08-hud-and-textures](08-hud-and-textures.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0004](adr/ADR-0004-camera-mira.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)

> Nada deste documento foi implementado ou testado. Os comportamentos do jogo (ações, botões, câmera, mira, lock-on) **ainda não foram inventariados**. Toda API, schema ou nome de tipo abaixo é **proposta** e não um recurso existente do PSPRecomp.

---

## 1. Objetivo e princípios

O objetivo é oferecer controles de PC de primeira classe sem alterar as mecânicas do jogo:
- teclado e mouse com câmera e mira próprias de PC;
- controle XInput, incluindo o do Xbox 360, com dois analógicos.

Princípios:

1. **Separar camadas.** A captura de dispositivos, os bindings, os contextos, as ações e a adaptação ao guest são componentes distintos e testáveis isoladamente.
2. **Ações reais apenas.** A lista de ações nasce do inventário do jogo ([SPIKE-INP-001](#7-pesquisas-spike)). Não se inventam botões nem habilidades.
3. **Sem editar o AOT.** Câmera e mira modernas usam hooks registrados (`register_function` / `register_native_fast_path` / hooks de dispatch), conforme [ADR-0001](adr/ADR-0001-limite-core-perfil.md) e [ADR-0004](adr/ADR-0004-camera-mira.md). A edição manual de `generated_unit_*.cpp`, padrão usado pelo VCS, é **proibida**.
4. **Coerência de mira.** Câmera, retículo, direção de mira, seleção de alvo e trajetória do disparo precisam concordar. Um mouse que só gira a câmera não prova que a mira funciona.
5. **Fallback original.** O preset próximo ao original, via sceCtrl, continua sempre disponível. Ele é o caminho P0 para jogar a primeira missão (GATE-G3).

---

## 2. Evidência atual

### 2.1 Imports do SOCOM relacionados a input (inspecionado em `BOOT.BIN`)

| Biblioteca | NID | Nome (fonte) | Presença no kit |
|---|---|---|---|
| sceCtrl | `0x1F4011E6` | `sceCtrlSetSamplingMode` (`src/nid_registry.cpp:89`) | Nome no core; HLE no VCS (`profiles/vcs/host/vcs_profile.cpp:6429`) |
| sceCtrl | `0x3A622550` | `sceCtrlPeekBufferPositive` (`src/nid_registry.cpp:91`) | Nome no core; HLE no VCS (`profiles/vcs/host/vcs_profile.cpp:6475`) |
| sceImpose | `0x8C943191` | a confirmar ([SPIKE-INP-003](#7-pesquisas-spike)) | Ausente do kit |

Consequência (inspecionado): pelos imports, o jogo lê o pad por *peek*, sem bloquear, e não importa `ReadBuffer` nem *latch*. A cadência de amostragem e o modo (digital ou analógico) usados em runtime são **desconhecidos** ([SPIKE-INP-002](#7-pesquisas-spike)).

O PSP tem **um único analógico**, um D-pad, quatro botões de face, L, R, Start e Select (fato de hardware). Qualquer esquema dual-stick depende de hooks e não de mapeamento.

### 2.2 O que o perfil VCS já tem (inspecionado; reutilizável por fork com proveniência, ADR-0001)

| Item | Evidência | Classificação | Observação para o SOCOM |
|---|---|---|---|
| Teclado por `GetAsyncKeyState` | `profiles/vcs/host/display_window.cpp:167` | Genérico | Lê o estado global; precisa respeitar o foco (já checado em `:740`). |
| Tabelas de teclas fixas (`constexpr`) | `display_window.cpp:74` (`kKeyBindings`), `:109` (`kMouseBindings`) | VCS (layout San Andreas) | Não são remapeáveis; serão substituídas pela camada de ações. |
| XInput carregado dinamicamente (`xinput1_4` → `1_3` → `9_1_0`) | `display_window.cpp:198-215` | Genérico | Reutilizar. Hoje lê **apenas o slot 0** (`:837`). |
| Mapeamento XInput → botões PSP | `display_window.cpp:835-859` | VCS | Layout de console do San Andreas; descartar. |
| Mouse por Raw Input (sem `RIDEV_INPUTSINK`) | `display_window.cpp:280-299`, `:483-486` | Genérico | Bom: para de girar ao perder o foco. |
| Foco (`WM_SETFOCUS` / `WM_KILLFOCUS`) | `display_window.cpp:270-275` | Genérico | Deltas descartados sem foco (`:734-740`). |
| Cursor oculto na área cliente | `display_window.cpp:304-313` | Genérico | Não há `ClipCursor`: o cursor não fica confinado. |
| Mouse → "taxa de stick" com curva `x/(x+k)` | `display_window.cpp:796-833` | VCS | **Contraria REQ-INP-006**: converte deslocamento em velocidade angular. |
| Leitura cacheada por 4 ms para chamadores do mesmo poll | `display_window.cpp:712-729` | Genérico | Útil contra deltas consumidos em dobro. |
| `HostInputState` (botões, analógico, `camera_x/y`, `accelerate/brake`) | `profiles/vcs/host/display_window.hpp:65-77` | Parametrizável | Os campos `accelerate`/`brake` são exclusivos de veículos do VCS. |
| HLE sceCtrl a partir de `effective_controller_buttons/analog()` | `vcs_profile.cpp:1414-1450`, `:6429-6491` | Genérico | Reutilizar como **adaptador original**. |
| Câmera do mouse via edição do AOT (~`0x0898E098` em `generated_unit_0098.cpp`) | `profiles/vcs/host/vcs_camera_input.hpp:9-14` | VCS, **padrão proibido** | Não é reproduzível pelo gerador; não copiar. |
| Detecção de veículo pela leitura de acessores | `display_window.cpp:747-751` | VCS | Ideia útil (contexto inferido de chamadas do guest), mas só se o RE confirmar algo equivalente no SOCOM. |
| Config `[Controls]`: `MouseSensitivity` 1..100, `InvertCameraY`, `CameraStick`, `ModernControlScheme` | `profiles/vcs/host/vcs_config.cpp:459-481`, `vcs_config.hpp:221-241` | Parametrizável | INI somente leitura e sem schema; substituído pela config versionada (ADR-0011). |

### 2.3 Layout do pad medido no jogo (executado em 2026-10-05)

O layout abaixo foi capturado da tela `SETTINGS > CONTROLLER LAYOUT` do próprio jogo pelo build recompilado, via `SNAP` do canal de controle.

| Botão PSP | Função no jogo |
|---|---|
| Analógico | Mover (frente/trás) e girar |
| L | Segurar: strafe · Tocar: ciclar alvos |
| R | Segurar: travar alvo (*target lock*) |
| ✕ | Disparar arma |
| □ | Interagir / recarregar |
| △ | Tocar: postura (*stance*) |
| ○ | TCM · Tocar: menu de comunicação |
| D-pad ↑ / ↓ | Modo de visão + / − |
| D-pad ← | Seleção de arma (também *ghost view*) |
| D-pad → | Alternar *freelook* (também *ghost view*) |
| SELECT | Mapa tático / estatísticas |
| START | Menu de pausa |

As opções do jogo (`SETTINGS > OPTIONS LIST`) incluem `LOOK SPEED`, `DEAD ZONE` e `Y-AXIS INVERT`. Isso confirma que a mira usa o próprio analógico; não há segundo eixo.

### 2.4 Esquema de PC implementado: padrão Call of Duty: Modern Warfare (`host/display_window.cpp`)

Pedido do usuário em 2026-10-06: os controles de teclado e mouse seguem o padrão de *CoD: Modern Warfare*, e o mouse gira a câmera **diretamente**, sem a taxa interpolada de um analógico de PSP.

**Mouse direto (hook nativo, ADR-0004), medido por RE nesta sessão:**

| Fato | Evidência |
|---|---|
| Ponteiro global do ator do jogador local | `0x08D1A9B8`, com 162 leituras no corpus |
| Orientação do ator | Quaternion `(x, y, z, w)` em `ator+128`; a pé, só *yaw*: `(0, sin θ/2, 0, cos θ/2)`. Dumps de RAM: 270° → 203,4° → 136,9° em dois giros de 30 vblanks |
| Estado real da orientação | `ator+96`. A física (`0x08A44DF8`) faz `ator+128 = Δq(ω·dt) ⊗ ator+96`, com ω em `ator+72` definido pelo analógico. A atualização de transform (`0x08A470A8`) copia `+128 → +96` e monta a matriz de mundo |
| Por que escrever os dois | Escrever só `+128` foi desfeito no quadro seguinte (medido com `PEEKF`) |

No pad-read de cada quadro (`sceCtrlPeekBufferPositive`), o HLE aplica o delta bruto do mouse como rotação de *yaw* de mundo, `q' = r(Δ) ⊗ q`, em `+96` e em `+128`. Uma contagem corresponde a `MouseSensitivity × 0,00016 rad` (o padrão 12 dá ≈ 0,11° por contagem), sem limite de taxa, *easing* nem zona morta. Nada é escrito se os quaternions não forem unitários (menus, cutscenes, ponteiro velho). Teste automatizado: `MOUSE 300 0` no canal de controle girou a visão 33° instantaneamente e o ângulo persistiu.

**Mira vertical pelo mouse (hook nativo), medida em 2026-10-06:**

| Fato | Evidência |
|---|---|
| *Pitch* da mira | Quaternion em torno do eixo X local em `ator+0xBF0`: `(sin p/2, 0, 0, cos p/2)`, com x positivo olhando para cima. Dumps em *freelook* para cima e para baixo: x = 0,2732 e −0,2925 |
| Quem escreve | `0x089FFD04` `SetAimPitch(ator = $a0, ângulo = $f12 rad)`, chamada a cada quadro pela lógica do soldado. Fora do *freelook* o ângulo é automático (alvo/terreno); no *freelook* vem do analógico. Ângulo 0 grava a identidade; os demais passam por `0x088B95C4`. Medido com write-watch em `ator+0xBF0` |
| Efeito | A câmera, o retículo e a arma seguem esse quaternion. Teste: `MOUSE 0 500` fez o personagem e a câmera olharem para o chão (−0,98 rad); `MOUSE 0 −700` subiu até o céu |

O hook (`host/socom_mouse_pitch.inc`) troca o ângulo que o jogo passa para o jogador local pelo ângulo acumulado do mouse:
- usa a mesma escala por contagem do giro horizontal e respeita `InvertCameraY`;
- limita a ±1,30 rad (cerca de 75°);
- enquanto o botão de travar alvo (R) está seguro, vale o ângulo do jogo, e o mouse se sincroniza com ele para não pular ao soltar;
- só assume depois do primeiro movimento vertical do mouse, então o controle continua com a mira automática do jogo.

**Troca direta de arma (hook nativo), medida em 2026-10-06:**

| Fato | Evidência |
|---|---|
| Componente de armas | `ator+0x79C`. `+0xA0` aponta de volta para o ator; `+0x50/+0x54` são o vetor de `Weapon*` na ordem da lista WEAPON SELECT; `+0x8C` é a arma equipada (`ator+0x828`) |
| Equipar | `0x08A115E8(componente, arma, 1)` → `0x08A18B8C(componente, arma, 0, 1)`. Rastreio `PSPRECOMP_TRACE_EQUIP`: todas as trocas do jogo passam por aí com esses argumentos |
| Correção | O D-pad ← **abre** a lista WEAPON SELECT (o jogo pausa a ação e equipa com ✕). Mapear a roda para ← só abria a lista |

`host/socom_weapon_select.inc`:
- a roda (próxima/anterior, com volta ao início) e as teclas 1–5 (slot n da lista) chamam o equip do próprio jogo, uma troca por entalhe ou toque;
- é ignorado com a pausa ou um painel abertos.

Teste (missões 1 e Polônia): roda ↓ trocou M4 → SMG, tecla 3 → granada, roda ↑ → SMG, tecla 1 → M4.

**Rodas de alta resolução:** antes, cada `WM_MOUSEWHEEL` era dividido por 120, e mensagens fracionárias viravam 0. Agora o total é acumulado e cada entalhe inteiro cruzado conta.

**Controles remapeáveis (`host/socom_controls.cpp`, painel CONTROLS):**
- **Bindings:** 25 ações (`InputAction`), cada uma com 2 slots de teclado/mouse (teclas, botões 1–5 e roda ↑/↓) e 2 slots de controle Xbox 360/XInput (botões, LT/RT).
- **Movimento:** fica fixo no analógico esquerdo do controle.
- **Arquivo:** `config/controls.ini`, ao lado de `hud.ini`.
- **Menus:** setas, Enter, Backspace, Esc e o pad por posição continuam fixos, para que menus e painéis sempre funcionem.

| Ação | Padrão teclado/mouse | Padrão controle | PSP |
|---|---|---|---|
| Mover / strafe | W S / A D | Analógico esquerdo | Analógico Y / L + analógico X |
| Andar devagar | Alt esquerdo | (deflexão do analógico) | Meia deflexão |
| Mirar (girar / *pitch*) | Mouse X / Y, direto | Analógico direito | Hooks nativos |
| Disparar | Botão esquerdo | RT, A | ✕ |
| Mirar / travar alvo | Botão direito | LT | R |
| Ciclar alvos | Botão do meio, Q | LB | L (toque) |
| Recarregar | R | X | □ |
| Interagir | F | — | □ |
| Postura | C, Ctrl esquerdo | Y | △ |
| Comandos de esquadrão (TCM) | E | B | ○ |
| Próxima / arma anterior | Roda ↓ / roda ↑ | RB / — | Equip nativo |
| Slot de arma 1–5 | 1–5 | — | Equip nativo |
| Menu de armas | X | D-pad ← | D-pad ← |
| Modo de visão + / − | N / B | D-pad ↑ / ↓ | D-pad ↑ / ↓ |
| *Freelook* | Z | D-pad →, RS | D-pad → |
| Mapa tático | Tab, M | Back | SELECT |
| Pausa | Esc | Start | START |

**Painel CONTROLS:**
- **DIGITAL CAMERA (tecla 0, remapeável):** abre o visor da câmera de fotos do operador.
  - **Onde está (medido):** a câmera é **equipamento**, não arma. Fica no segundo vetor do componente de armas (component+0x60/+0x64, com BINOCULARS e DIGITAL CAMERA); a definição do item está em +0x4 e o nome inline em +0x8.
  - **Como equipa:** WEAPON SELECT lista armas e depois equipamentos, e escolhe com `0x08A11A18(component, índice)`. Para equipamento, isso chama `0x08A18B8C(component, 0, item, 1)`. A tecla 0 chama a mesma rotina com o índice da câmera (capturado com `PSPRECOMP_TRACE_EQUIP` numa escolha nativa da câmera na P334).
  - **Medido na P334:** tecla 0 → visor com FREELOOK, igual ao da lista do jogo; o mouse move o visor; tecla 1 → volta ao M4A1.
  - Sem câmera no loadout (ex.: P331), aparece o aviso "NO DIGITAL CAMERA IN THIS LOADOUT".
- **Menus do host (MODS, slots, OPTIONS):** o analógico esquerdo X também vale ←/→, para ajustar sliders.
- **Aim Assist OFF (MODS, [09 §14.3](09-modding.md)):**
  - o botão do lock (R do PSP) é mascarado na missão;
  - o analógico direito Y do controle Xbox controla o pitch (1,6 rad/s, escalado pelo zoom);
  - o mouse já controlava o pitch.
- **Onde abre:** pausa → OPTIONS → CONTROLS (OPTIONS é o id 5 do menu de pausa, sem uso no jogo; ver [08 §B2.1](08-hud-and-textures.md)) ou SETTINGS → aba CONTROLLER LAYOUT. Nessa aba a tabela é desenhada opaca sobre o desenho do PSP (detecção pelo subtítulo `CONTROLLER LAYOUT` em 0x08D88CD8); ✕/Enter ou um clique entra nela, ○ volta à coluna de abas, e o ✕ do jogo fica mascarado ali (só alternava o desenho entre COMMON/ONLINE CONTROLS).
- **Arquivo versionado:** `Version=2`. Um `controls.ini` da versão 1 com os padrões antigos (CYCLE TARGETS = MOUSE3, Q / LB; FREELOOK pad = DPAD RIGHT, RS) é migrado para os novos, e códigos já usados no arquivo não são roubados por padrões de ações novas.
- **Navegação:** ↑/↓ escolhe a ação; ←/→ escolhe a coluna (KEY 1, KEY 2, PAD 1, PAD 2).
- **Remapear:** ✕ espera a próxima tecla, botão do mouse, entalhe da roda ou botão do controle, conforme a coluna.
- **Durante a espera:** Esc cancela e DEL limpa o slot.
- **Fora da espera:** DEL ou □ limpam o slot.
- **Sem conflito:** um código atribuído sai da ação que o tinha antes.
- **Restaurar:** RESET TO DEFAULTS volta ao padrão.

Teste: Reload remapeado para T pelo painel; `controls.ini` passou a ter `Reload.Keys=T,`.

**Pendência:** o limiar "toque × segurar" de L, que afeta toques curtos em A/D.

---

## 3. Arquitetura proposta da camada de ações

```text
 Dispositivos            Bindings              Contextos             Ações                 Adaptadores guest
┌──────────────┐   ┌─────────────────┐   ┌────────────────┐   ┌────────────────┐   ┌──────────────────────────┐
│ Raw Input KB │──▶│ BindingResolver │──▶│ ContextStack   │──▶│ ActionState    │──▶│ PspPadAdapter (sceCtrl)  │ preset original (P0)
│ Raw Input M  │   │ (perfil ativo)  │   │ menu/gameplay/ │   │ digital/eixo/  │   │ NativeAimAdapter (hooks) │ preset moderno (P1)
│ XInput 0..3  │   └─────────────────┘   │ outros após    │   │ delta          │   └──────────────────────────┘
└──────────────┘                         │ SPIKE-INP-001  │   └────────────────┘
        ▲ foco/hot-plug                  └────────────────┘
```

- **DeviceCapture** reúne eventos e amostras de teclado e mouse (Raw Input, só com foco) e de XInput (slots 0..3), com carimbo de tempo do host.
- **BindingResolver** traduz cada entrada física em ação, de acordo com o perfil de bindings ativo.
- **ContextStack** mantém o contexto ativo. `menu` e `gameplay` são genéricos; os demais, como mira ou zoom, só existem se o inventário os confirmar. A detecção de contexto vem de sinais do guest identificados em RE, nunca de suposições.
- **ActionState** consolida as ações em três tipos:
  - `Digital` (pressionado/solto, com borda);
  - `Axis` (valor contínuo de -1..1, para analógicos e gatilhos);
  - `Delta` (deslocamento acumulado desde a última leitura do guest, para o mouse).
- **Adaptadores guest:**
  - `PspPadAdapter` produz o buffer do sceCtrl (bitmask + analógico de 8 bits) consumido pelo HLE `0x3A622550`. É o preset original e o fallback sempre disponível.
  - `NativeAimAdapter` escreve diretamente o estado de câmera e mira do guest em pontos de hook comprovados ([ADR-0004](adr/ADR-0004-camera-mira.md)). Ele não existe até o [SPIKE-INP-001](#7-pesquisas-spike) localizar esses estados.

### 3.1 API proposta (C++, perfil `socom_ftb`; nomes provisórios)

```cpp
// PROPOSTA — não existe no PSPRecomp.
namespace socom::input {
enum class ActionKind : std::uint8_t { Digital, Axis, Delta };
struct ActionId { std::uint16_t value; };            // gerado do inventário (SPIKE-INP-001)
struct ActionSample { float axis; std::int32_t delta_x, delta_y; bool down, pressed, released; };

class ActionLayer {
public:
    void poll(std::chrono::steady_clock::time_point now);   // 1x por amostragem do guest
    [[nodiscard]] ActionSample sample(ActionId) const;
    void set_context(ContextId);                            // dirigido por sinais do guest
    void on_focus_lost();                                   // solta tudo, libera captura
    [[nodiscard]] DeviceKind active_device() const;         // para prompts (com histerese)
};

struct GuestAdapter {                                   // PspPadAdapter / NativeAimAdapter
    virtual void apply(const ActionLayer&, GuestFrameInfo) = 0;
};
}
```

**Ponto de integração com o guest:** a amostragem acontece no HLE `sceCtrlPeekBufferPositive` (cadência ditada pelo jogo) e, para o `NativeAimAdapter`, no hook do ponto de leitura de câmera e mira. **Não** há tick próprio paralelo ao do jogo; isso evita input duplicado ou perdido (ver [06-timing-and-60fps](06-timing-and-60fps.md)).

---

## 4. Features

### 4.1 Captura de dispositivos, foco e robustez

- **Objetivo:** entrada confiável sem botões presos, sem duplicação e com liberação correta ao perder o foco.
- **Escopo:**
  - teclado e mouse por Raw Input registrado na janela, sem `RIDEV_INPUTSINK`;
  - XInput nos 4 slots, com escolha do slot ativo pelo último uso;
  - `WM_KILLFOCUS`, minimizar, Alt+Tab e travamento de tela.
- **Não objetivos:** DirectInput, Steam Input, DualShock/DualSense nativos, giroscópio (avaliar em P2).
- **Evidência:** VCS `display_window.cpp:270-299, 483-486, 734-740` (inspecionado).
- **Dependências:** janela e presenter herdados do VCS (ADR-0002, [05-graphics-and-widescreen](05-graphics-and-widescreen.md)).
- **Integração:** `DeviceCapture` ↔ thread de UI da janela; leitura pelo `ActionLayer::poll`.
- **Estados de erro:**
  - XInput indisponível → apenas teclado e mouse, com log de aviso;
  - `RegisterRawInputDevices` falha → fallback para mensagens de mouse com aviso;
  - controle desconectado no meio do jogo → ações do slot zeradas e pausa sugerida (não forçada) apenas se o jogo oferecer pausa via Start.
- **Fallback:** o preset original continua operando com o dispositivo restante.
- **Riscos:**
  - `GetAsyncKeyState` lê estado global e pode capturar teclas pressionadas em outra janela; mitigar com o filtro de foco e as bordas zeradas no ganho de foco;
  - deltas acumulados durante a perda de foco; mitigar descartando-os, como o VCS já faz.
- **Testes:** TEST-INP-001, TEST-INP-002, TEST-INP-003, TEST-INP-004.
- **Critérios de aceite:**
  - ao perder o foco: todas as ações soltas no próximo poll, cursor liberado e nenhum delta aplicado ao voltar;
  - nenhuma ação "presa" após 1000 ciclos sintéticos de foco/desfoco;
  - hot-plug detectado em ≤ 1 s, sem crash.
- **DoD:** testes públicos verdes; teste local de Alt+Tab no menu e em missão registrado no `validation-report`.

Requisitos: **REQ-INP-001** (liberar input e captura ao perder foco) · **REQ-INP-002** (sem input duplicado ou preso; conflito menu × gameplay resolvido por contexto).

### 4.2 Bindings, contextos e persistência

- **Objetivo:** remapeamento completo e persistente, com detecção de conflitos.
- **Escopo:**
  - perfis de bindings por dispositivo;
  - múltiplas entradas por ação;
  - modificadores simples;
  - conflitos dentro do mesmo contexto bloqueados com mensagem;
  - restauração de padrões.
- **Não objetivos:** macros, turbo, scripts.
- **Evidência:** VCS só tem tabelas fixas (`display_window.cpp:74, 109`), sem remapeamento.
- **Dependências:** config versionada e persistência ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md), [11-packaging](11-packaging.md)); inventário de ações (SPIKE-INP-001).
- **Integração:** `settings/` do perfil; UI nativa de configuração (prompt §13).
- **Schema proposto:** [§5](#5-schema-proposto-de-bindings).
- **Estados de erro:**
  - arquivo inválido → padrões carregados, o arquivo é preservado como `.invalid-<timestamp>` e há diagnóstico;
  - ação desconhecida (schema mais novo) → ignorada com aviso, nunca apagada.
- **Fallback:** preset original embutido no executável (`defaults/`).
- **Riscos:** IDs de ação instáveis entre versões; mitigar com IDs textuais estáveis e migração por `schema_version`.
- **Testes:** TEST-INP-005, TEST-INP-006.
- **Critérios de aceite:** um binding alterado sobrevive a reinício e a atualização de versão; um conflito é recusado; "restaurar padrões" volta ao preset escolhido.
- **DoD:** schema publicado em `config/schemas/` (G4); migração v1→v2 coberta por teste público.

Requisito: **REQ-INP-003** (remapeamento persistente com conflitos e restauração).

### 4.3 Adaptador original (sceCtrl), preset "original"

- **Objetivo:** permitir jogar todo o jogo com o esquema mais próximo do PSP, base para G2 e G3.
- **Escopo:**
  - ações mapeadas para a bitmask PSP e o analógico único de 8 bits no buffer do `sceCtrlPeekBufferPositive`;
  - semântica do `sceCtrlSetSamplingMode` respeitada (o modo digital zera ou centraliza o analógico).
- **Não objetivos:** câmera e mira livres (vão para §4.4).
- **Evidência:** HLE VCS `vcs_profile.cpp:6429-6491` (inspecionado); NIDs importados pelo SOCOM (§2.1).
- **Dependências:** fork do HLE sceCtrl (G2, [04-runtime-and-hle](04-runtime-and-hle.md)).
- **Integração:** `PspPadAdapter::apply` chamado dentro do HLE de peek.
- **Estados de erro:** buffer guest inválido leva a erro de HLE diagnosticado. Não há "sucesso" silencioso.
- **Fallback:** é ele próprio o fallback de todos os presets.
- **Riscos:**
  - o jogo pode amostrar o pad numa cadência diferente da do vblank; um pulso de mouse ou roda pode cair entre amostras (lição do VCS em `display_window.cpp:781-793`);
  - mitigar com bordas mantidas até a próxima leitura do guest.
- **Testes:** TEST-INP-007, TEST-INP-008.
- **Critérios de aceite:** todas as ações do inventário são alcançáveis por teclado e por XInput no preset original; menus completos navegáveis.
- **DoD:** fluxo completo de G3 (perfil → missão → salvar → carregar) executado apenas com o preset original, em teclado e em controle.

Requisito: **REQ-INP-004** (preset original completo via sceCtrl; P0).

### 4.4 Câmera e mira nativas, preset "moderno" ([ADR-0004](adr/ADR-0004-camera-mira.md))

- **Objetivo:** câmera e mira de PC, com mouse como deslocamento angular e analógico direito como velocidade angular, mantendo coerência total de mira.
- **Escopo:**
  - hooks nos pontos onde o guest **lê ou integra** a orientação da câmera e da mira (a localizar);
  - escrita do yaw/pitch alvo;
  - limites de pitch e zoom respeitados.
- **Não objetivos:**
  - alterar dano, dispersão ou balística;
  - remover lock-on ou assistência sem documentar;
  - editar o corpus gerado.
- **Evidência:** nenhuma no SOCOM (estado **desconhecido**). No VCS, o equivalente foi feito por edição do AOT (`vcs_camera_input.hpp:9-14`), o que é **inspecionado e rejeitado como padrão**.
- **Dependências:**
  - SPIKE-INP-001 (localização e semântica de câmera, retículo, direção de mira, seleção de alvo e disparo);
  - registro de hooks por variante ([03-reverse-engineering](03-reverse-engineering.md));
  - timing ([06-timing-and-60fps](06-timing-and-60fps.md)), porque a câmera não pode ser atualizada fora do tick da simulação sem estratégia explícita.
- **Integração:**
  - `NativeAimAdapter` registrado via `register_function` ou `register_native_fast_path` (`include/psprecomp/runtime.hpp:83, 113`) ou hook de dispatch;
  - cada hook com variante, módulo, endereço comprovado, assinatura, convenção, preservação de estado, efeito, fallback e teste.
- **Regras de unidade:**
  - **mouse:** `Δângulo = Δcontagens × sensibilidade` (graus por contagem), **sem multiplicar por deltaTime**;
  - **analógico direito:** `Δângulo = velocidade(curva(eixo)) × Δt_sim`, integrado no tempo da simulação.
- **Estados de erro:**
  - hook não encontrado ou variante diferente → preset moderno desabilitado com diagnóstico; o original continua;
  - leitura de estado guest fora do intervalo → clamp e log.
- **Fallback:** adaptador provisório por emulação de botões ou analógico do sceCtrl (o mouse vira entrada do analógico ou dos botões de câmera que o jogo tiver). É explicitamente marcado como **provisório e não conforme** a REQ-INP-006.
- **Riscos:**
  - estado de mira replicado em várias estruturas (câmera × arma × IA de seleção de alvo);
  - atualizar só uma quebra a coerência.
- **Testes:** TEST-INP-009, TEST-INP-010, TEST-INP-011.
- **Critérios de aceite:**
  - retículo, direção de disparo e trajetória coincidem com o centro de mira em tiros de teste a distâncias variadas;
  - seleção de alvo coerente;
  - nenhuma alteração de cadência de tiro;
  - mouse sem aceleração produz o mesmo ângulo para o mesmo deslocamento, independentemente do FPS.
- **DoD:** ADR-0004 aceito; hooks registrados no manifesto de patches da variante; testes locais com captura de vídeo arquivada localmente.

Requisitos: **REQ-INP-005** (coerência câmera/retículo/mira/alvo/trajetória) · **REQ-INP-006** (mouse como deslocamento, sem deltaTime) · **REQ-INP-007** (analógico direito integrado no tempo, com integração real à câmera, sem presumir dual-stick).

### 4.5 Teclado e mouse

- **Objetivo:** esquema de PC configurável.
- **Escopo:**
  - WASD como padrão **proposto** para movimento, mapeado para o analógico esquerdo virtual no preset original e para ações de movimento no moderno;
  - captura relativa do mouse (cursor oculto e confinado à área cliente enquanto em gameplay com foco);
  - sensibilidade X/Y separada;
  - sensibilidade de zoom (se o inventário confirmar zoom ou mira com zoom);
  - inversão de Y opcional;
  - aceleração e suavização **desativadas por padrão** e desativáveis sempre;
  - roda do mouse configurável.
- **Não objetivos:** cursor de mouse nos menus (P2, avaliar).
- **Evidência:** VCS esconde o cursor (`display_window.cpp:304-313`) mas não confina; a curva de sensibilidade do VCS (`:824-833`) é rate-based e será substituída.
- **Dependências:** §4.1–§4.4.
- **Integração:** `DeviceCapture` (Raw Input), `ActionLayer` com ações do tipo `Delta`.
- **Estados de erro:** perda do confinamento (outra janela, UAC) → liberar e recapturar no próximo foco.
- **Fallback:** sem mouse → só teclado, com câmera por teclas se o jogo tiver ações de câmera.
- **Riscos:** confinamento por `ClipCursor` conflita com várias janelas e monitores; mitigar reaplicando no `WM_SIZE`/`WM_MOVE`/`WM_ACTIVATE` e liberando em menus de sistema.
- **Testes:** TEST-INP-012, TEST-INP-013.
- **Critérios de aceite:** com aceleração e suavização desligadas, a relação contagens → graus é linear e igual a 30 e a 60 FPS (tolerância definida em [10-testing](10-testing.md)); inversão aplicada só ao eixo escolhido.
- **DoD:** opções na UI e na config versionada; teste de linearidade público e verde.

Requisito: **REQ-INP-008** (KB/M configurável; WASD padrão proposto; captura relativa; sensibilidade X/Y/zoom; inversão; aceleração e suavização desativáveis).

### 4.6 Controle XInput

- **Objetivo:** controle Xbox 360 e compatíveis com recursos completos.
- **Escopo:**
  - analógicos esquerdo e direito;
  - gatilhos independentes (eixo 0..1, com limiar configurável para ações digitais);
  - deadzone radial interna e externa por stick;
  - curvas (linear, quadrática, custom);
  - sensibilidade;
  - remapeamento;
  - hot-plug em 4 slots;
  - desconexão segura.
- **Não objetivos:** vibração (avaliar se o jogo tem eventos equivalentes; o PSP não tem motor de vibração); controles não XInput.
- **Evidência:** loader dinâmico do VCS (`display_window.cpp:198-215`) lê só o slot 0 (`:837`).
- **Dependências:** §4.1–§4.4. O analógico direito só controla a câmera via `NativeAimAdapter`; no preset original, ele não tem destino nativo, porque o PSP não possui segundo analógico.
- **Integração:** `DeviceCapture` faz poll XInput a cada `ActionLayer::poll`.
- **Estados de erro:** `ERROR_DEVICE_NOT_CONNECTED` leva a slot inativo e ações zeradas, sem log em loop (rate-limit).
- **Fallback:** sem o adaptador nativo, o analógico direito pode ser mapeado para ações de câmera discretas do jogo (se existirem). Isso é documentado como limitação.
- **Riscos:**
  - drift de analógico interpretado como troca de dispositivo (§4.8);
  - polling de slots vazios custoso em algumas versões do XInput; mitigar com backoff de re-detecção.
- **Testes:** TEST-INP-014, TEST-INP-015, TEST-INP-016.
- **Critérios de aceite:** deadzones e curvas aplicadas conforme fórmula documentada; reconexão retoma sem reiniciar; gatilhos distinguem L e R.
- **DoD:** testes públicos das funções de eixo; teste local de hot-plug em menu e em missão.

Requisito: **REQ-INP-009** (XInput completo: dois analógicos, gatilhos independentes, deadzones, curvas, sensibilidade, remapeamento, hot-plug, desconexão segura).

### 4.7 Presets, lock-on e assistência

- **Objetivo:** dois presets claros e mecânicas documentadas.
- **Escopo:**
  - **preset "original"**: layout próximo ao PSP, sem câmera nova;
  - **preset "moderno"**: câmera e mira nativas, dual-stick e mouse;
  - comportamento de lock-on/assistência (se existir no jogo) documentado **por dispositivo** e por preset; qualquer mudança em relação ao original aparece como opção explícita, nunca como remoção silenciosa.
- **Não objetivos:** criar assistência de mira nova sem ADR.
- **Evidência:** nenhuma (desconhecido; depende do SPIKE-INP-001).
- **Dependências:** §4.3, §4.4, SPIKE-INP-001.
- **Estados de erro:** preset moderno indisponível (hooks ausentes) → UI mostra "indisponível nesta variante" e mantém o original.
- **Riscos:** o mouse com lock-on pode "brigar" com a mira manual; definir a precedência por preset.
- **Testes:** TEST-INP-017.
- **Critérios de aceite:** tabela final "mecânica × dispositivo × preset" publicada em G4 e verificada em teste local.
- **DoD:** a tabela consta neste documento (atualizado), na UI de ajuda e no README da versão.

Requisitos: **REQ-INP-010** (presets original e moderno) · **REQ-INP-011** (lock-on/assistência documentados por dispositivo; sem remoção silenciosa).

### 4.8 Menus e prompts por dispositivo

- **Objetivo:** menus 100% operáveis por controle; prompts de botão que acompanham o dispositivo ativo.
- **Escopo:**
  - navegação, confirmação e cancelamento em todos os menus do jogo e da UI nativa;
  - troca de dispositivo ativo com **histerese**: o analógico só conta acima da deadzone externa por N ms; o mouse só conta acima de M contagens;
  - glifos de teclado, Xbox ou PSP.
- **Não objetivos:** substituir texturas de glifos do jogo, que dependem do pipeline de texturas e do inventário de glifos ([08-hud-and-textures](08-hud-and-textures.md)).
- **Evidência:** desconhecido; os prompts do jogo podem ser texturas fixas (PSP), o que exigiria substituição de textura por dispositivo.
- **Dependências:** §4.1, pipeline de texturas (G6) para glifos dinâmicos.
- **Estados de erro:** glifo ausente → texto alternativo na UI nativa; glifo original no jogo.
- **Riscos:** oscilação de prompts por drift; mitigar com histerese testada.
- **Testes:** TEST-INP-018, TEST-INP-019.
- **Critérios de aceite:** nenhum menu exige teclado ou mouse; prompts não alternam com controle em repouso por 10 min com drift simulado.
- **DoD:** teste local de navegação completa só com controle.

Requisitos: **REQ-INP-012** (menus 100% por controle) · **REQ-INP-013** (prompts seguem o dispositivo ativo com histerese).

---

## 5. Schema proposto de bindings

> **Conceitual.** Os IDs de ação são placeholders até o SPIKE-INP-001; nada aqui é suportado hoje.

```json
{
  "schema_version": 1,
  "variant": "ucus98615_v101",
  "preset": "modern",
  "devices": {
    "keyboard_mouse": {
      "mouse": { "sensitivity_x": 0.022, "sensitivity_y": 0.022, "zoom_sensitivity_scale": 1.0,
                 "invert_y": false, "acceleration": false, "smoothing": false },
      "bindings": { "<action_id>": ["Key:W"], "<action_id_2>": ["Mouse:Left"] }
    },
    "xinput": {
      "left_stick":  { "deadzone_inner": 0.15, "deadzone_outer": 0.95, "curve": "linear" },
      "right_stick": { "deadzone_inner": 0.12, "deadzone_outer": 0.95, "curve": "quadratic",
                       "yaw_deg_per_s": 180.0, "pitch_deg_per_s": 120.0 },
      "trigger_threshold": 0.3,
      "bindings": { "<action_id>": ["Pad:A"] }
    }
  },
  "prompt_hysteresis": { "stick_ms": 150, "mouse_counts": 4 }
}
```

Os valores numéricos são **exemplos**, não metas. Os padrões finais serão definidos em G4, com testes.

---

## 6. Requisitos (resumo)

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-INP-001 | Liberar botões e captura ao perder foco; descartar deltas | P0 | GATE-G2 (base) / GATE-G4 |
| REQ-INP-002 | Sem input duplicado ou preso; contexto menu × gameplay | P0 | GATE-G3 |
| REQ-INP-003 | Remapeamento persistente, conflitos, restaurar padrões | P1 | GATE-G4 |
| REQ-INP-004 | Preset original completo via sceCtrl (teclado + XInput) | P0 | GATE-G3 |
| REQ-INP-005 | Coerência câmera/retículo/mira/alvo/trajetória | P1 | GATE-G4 |
| REQ-INP-006 | Mouse como deslocamento angular, sem deltaTime | P1 | GATE-G4 |
| REQ-INP-007 | Analógico direito integrado no tempo de simulação, com hooks | P1 | GATE-G4 |
| REQ-INP-008 | KB/M: WASD proposto, captura relativa, sensibilidades, inversão, sem aceleração/suavização forçadas | P1 | GATE-G4 |
| REQ-INP-009 | XInput completo (2 sticks, gatilhos, deadzones, curvas, hot-plug, desconexão) | P1 | GATE-G4 |
| REQ-INP-010 | Presets original e moderno | P1 | GATE-G4 |
| REQ-INP-011 | Lock-on/assistência documentados por dispositivo | P1 | GATE-G4 |
| REQ-INP-012 | Menus 100% por controle | P0 | GATE-G3 |
| REQ-INP-013 | Prompts seguem o dispositivo ativo com histerese | P1 | GATE-G4 |

---

## 7. Pesquisas (SPIKE)

| ID | Pergunta | Método | Saída | Bloqueia | Gate |
|---|---|---|---|---|---|
| SPIKE-INP-001 | Quais são as ações reais do jogo e onde ficam câmera, retículo, direção de mira, seleção de alvo e disparo? | Tabela de controles do jogo (manual, se o usuário fornecer, e menus em execução); traços de leitura do buffer sceCtrl até as estruturas que consomem cada bit e eixo (`PSPRECOMP_TRACE_MEM`, write-watch `PSPRECOMP_WATCH_WRITE`); RE estática do BOOT.BIN | Inventário de ações + candidatos de hook com evidência, status "pendente" até validar | §4.4, §4.7, §5 | Após GATE-G2 |
| SPIKE-INP-002 | Com que cadência e em qual modo o jogo amostra o pad (peek por frame? thread dedicada?) | Histograma HLE de `0x3A622550` e `0x1F4011E6` por vblank | Cadência medida e modo | §4.3, interação com [06](06-timing-and-60fps.md) | GATE-G2 |
| SPIKE-INP-003 | Para que o jogo usa `sceImpose` (`0x8C943191`)? | Identificar o nome do NID (SPIKE-RE-003) e observar chamadas | Semântica mínima e HLE correto | Botões e indicadores de sistema | GATE-G2 |

---

## 8. Testes

| ID | Descrição | Tipo |
|---|---|---|
| TEST-INP-001 | Perda de foco → todas as ações soltas e captura liberada no próximo poll | público (fixture sintética) |
| TEST-INP-002 | Deltas de mouse durante desfoco descartados ao voltar | público (fixture sintética) |
| TEST-INP-003 | 1000 ciclos foco/desfoco sem ação presa | público (fixture sintética) |
| TEST-INP-004 | Alt+Tab no menu e em missão sem ação presa nem giro de câmera | local (exige o jogo) |
| TEST-INP-005 | Binding alterado persiste após reinício e atualização de versão (cópia de config entre duas pastas de versão) | público (fixture sintética) |
| TEST-INP-006 | Conflito de binding no mesmo contexto é recusado; restaurar padrões funciona | público (fixture sintética) |
| TEST-INP-007 | `PspPadAdapter` gera bitmask e analógico corretos, incluindo modo digital × analógico | público (fixture sintética) |
| TEST-INP-008 | Fluxo G3 completo só com preset original, em teclado e em controle | local (exige o jogo) |
| TEST-INP-009 | Coerência: retículo × ponto de impacto × trajetória em distâncias variadas | local (exige o jogo) |
| TEST-INP-010 | Mesmo deslocamento de mouse → mesmo ângulo a 30 e a 60 FPS (sem deltaTime) | público (fixture sintética) + local |
| TEST-INP-011 | Analógico direito: ângulo integrado proporcional ao tempo de simulação | público (fixture sintética) + local |
| TEST-INP-012 | Linearidade contagens → graus com aceleração e suavização desligadas | público (fixture sintética) |
| TEST-INP-013 | Confinamento do cursor: reaplicado após mover, redimensionar e trocar de monitor; liberado em menus de sistema | local (exige o jogo) |
| TEST-INP-014 | Deadzones radiais e curvas conforme fórmula | público (fixture sintética) |
| TEST-INP-015 | Hot-plug e desconexão em menu e em missão | local (exige o jogo) |
| TEST-INP-016 | Gatilhos L e R independentes com limiar configurável | público (fixture sintética) |
| TEST-INP-017 | Tabela mecânica × dispositivo × preset (lock-on/assistência) verificada | local (exige o jogo) |
| TEST-INP-018 | Navegação completa de todos os menus só com controle | local (exige o jogo) |
| TEST-INP-019 | Prompts estáveis com drift simulado por 10 min; troca correta ao usar outro dispositivo | público (fixture sintética) + local |

## 9. Riscos consolidados

| Risco | Impacto | Mitigação |
|---|---|---|
| Estado de câmera e mira espalhado em várias estruturas | Mira incoerente | SPIKE-INP-001 com write-watch; testes TEST-INP-009 |
| Leitura de câmera fora do tick da simulação | Jitter a 60 FPS | Integração definida junto com o ADR-0003 |
| Repetir o padrão VCS (edição do AOT) | Regressão silenciosa ao regenerar | Proibido pelo ADR-0001; revisão obrigatória |
| Pulsos curtos (roda, cliques) perdidos entre amostras | Ações ignoradas | Bordas mantidas até a leitura do guest |

## 10. Definition of Done do documento

- Inventário de ações (SPIKE-INP-001) incorporado ao §5, com IDs estáveis.
- Tabela de lock-on/assistência preenchida.
- Todos os REQ-INP com teste e gate em [10-testing](10-testing.md) e [12-backlog-and-gates](12-backlog-and-gates.md).

---

## 11. Validação do controle Xbox sem hardware (2026-10-07)

Não há controle físico na máquina de teste. Para exercitar o caminho do XInput, o canal de controle ganhou `XPAD <botões> [LT=n] [RT=n] [LX=n] [LY=n] [RX=n] [RY=n] [ms]` (layout XInput: `A`, `B`, `X`, `Y`, `LB`, `RB`, `BACK`, `START`, `LS`, `RS`, `UP`/`DOWN`/`LEFT`/`RIGHT`; eixos −32768..32767). O estado injetado substitui a leitura de `XInputGetState` dentro de `read_pad()`, então passa exatamente pelo mesmo código de um controle conectado: zona morta, limiar dos gatilhos, bindings do `controls.ini`, layout fixo dos menus e máscaras de input.

Medido na missão 1 ([10](10-testing.md) §7): analógico esquerdo anda, direito gira, RT dispara (30 → 15 munições em 1,5 s), A dispara, START pausa, D-pad e A/B navegam a pausa, OPTIONS e HUD ELEMENTS (preset NO HUD aplicado e gravado). **Ainda não validado:** um controle físico (vibração, hot-plug real, desconexão), que depende de hardware.
