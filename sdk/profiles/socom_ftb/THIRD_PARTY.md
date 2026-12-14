# Componentes de terceiros do perfil `socom_ftb`

Revisão de licenças e proveniência para os pacotes em `dists/` (TASK-G7-04, [ADR-0008](docs/adr/ADR-0008-distribuicao-proveniencia.md)). Os textos completos das licenças ficam em [`licenses/`](licenses/) e são copiados para `app/licenses/` em cada pacote.

| Componente | Onde entra | Licença | Arquivo no pacote | Observação |
|---|---|---|---|---|
| PSPRecomp (framework: loader ELF, decoder Allegrex, codegen, runtime) | Compilado no `socom-ftb.exe` | MIT, © 2026 PSPRecomp contributors | `app/licenses/LICENSE-PSPRecomp.txt` | Base `f6e7d41` com mudanças locais genéricas no core |
| Perfil VCS do PSPRecomp (código GE, D3D12, áudio, janela, HLE), copiado com proveniência | Compilado no `socom-ftb.exe` | MIT (mesmo repositório) | `app/licenses/LICENSE-PSPRecomp.txt` | Fork em `host/`; sem símbolos `kVcs*`, CloudWorks, SMAA, SimulateHDR nem Project2DFX (TEST-GFX-012) |
| ThirteenAG WidescreenFixesPack (plugin GTAVCS.WidescreenFix): correção de retângulos 2D em widescreen | Trecho portado em `host/ge_renderer.cpp` (redução da HUD 2D) | MIT, © 2018 ThirteenAG | `app/licenses/LICENSE-ThirteenAG-WidescreenFixesPack.txt` | Atribuição no comentário do código |
| FFmpeg 7.1 (`avcodec-61`, `avformat-61`, `avutil-59`, `swresample-5`, `swscale-8`) | DLLs ao lado do executável, linkagem dinâmica; headers, import libs e DLLs vendorizados em [`third_party/ffmpeg/`](third_party/ffmpeg/) (cópia do build usado pelo perfil VCS) | LGPL 2.1 ou posterior | `app/licenses/FFmpeg-COPYING.LGPLv2.1.txt`, `app/licenses/FFmpeg-SOURCE.txt` | Build MSVC `--disable-everything` só com `atrac3p` e `h264`; sem `--enable-gpl`/`--enable-nonfree` (linha de configuração lida das próprias DLLs). Oferta de fonte e instruções de troca em `FFmpeg-SOURCE.txt` |
| Ícone do aplicativo | Recurso do `socom-ftb.exe` | Original deste perfil (gerado por `tools/make_icon.py`) | — | Não usa arte do jogo |
| Microsoft C/C++ runtime | Ligado estaticamente (`/MT`) | Licença do Visual Studio (código redistribuível) | — | Sem DLLs `VCRUNTIME`/`MSVCP` no pacote |
| Componentes do Windows (`d3d12`, `dxgi`, `d3dcompiler_47`, `xinput1_4`, `Cabinet`, `bcrypt`, `winmm`) | Sistema operacional | — | — | Não são copiados para o pacote |

## O que **não** está em nenhum pacote

- A ISO, o `BOOT.BIN`/`EBOOT.BIN`, os PRX e qualquer arquivo de `PSP_GAME/` (o jogador importa a própria cópia na primeira execução).
- O corpus C++ gerado (`generated/`), as análises (`analysis/`), as capturas (`captures/`), saves e dumps.
- CloudWorks (CC BY-NC-SA), SMAA, SimulateHDR e Project2DFX do perfil VCS.

O `socom-ftb.exe` contém o código do jogo **traduzido** para x64 pela recompilação estática. A decisão sobre publicar esse binário está registrada no [ADR-0008](docs/adr/ADR-0008-distribuicao-proveniencia.md).
