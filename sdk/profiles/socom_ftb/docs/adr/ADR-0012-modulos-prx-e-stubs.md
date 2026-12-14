# ADR-0012 — Módulos PRX dinâmicos e política de stubs (rede e USB)

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [04-runtime-and-hle](../04-runtime-and-hle.md), [03-reverse-engineering](../03-reverse-engineering.md)

## Contexto

- `USRDIR/RUN/PRX` contém 7 módulos, todos bibliotecas Sony em formato `~PSP` criptografado:
  - kernel: `audiocodec`, `mpegbase`, `sc_sascore`, `usbpspcm`, `videocodec`;
  - user: `libatrac3plus`, `mpeg`.
- O jogo importa:
  - 7 NIDs de `ModuleMgrForUser`;
  - 53 funções de rede;
  - 4 funções de `sceUsb`.

## Decisão

1. **Módulos dinâmicos**
   - `sceKernelLoadModule` e `StartModule` (ou equivalentes, a confirmar no SPIKE-RE-003) retornam handles HLE válidos para esses 7 caminhos.
   - As bibliotecas que eles exportam são implementadas em HLE no perfil.
   - **Qualquer outro módulo** gera erro diagnosticado e para a execução. Nunca é ignorado em silêncio.
   - O SPIKE-RE-004 confirma em runtime que não há overlays de código do jogo.
2. **Rede e USB**
   - Bibliotecas cobertas: sceNet, Inet, Apctl, Adhoc, Adhocctl, Resolver, WlanDrv e USB.
   - Multiplayer, voz e USB ficam fora da primeira entrega.
   - O HLE responde de forma coerente com **ausência de adaptador ou de conexão**, com códigos de erro documentados por NID, para que o fluxo offline siga.
3. **Política de stubs**
   - Cada import recebe uma classe: `implemented`, `offline` (ausência coerente de hardware ou rede), `research` (provisório, de pesquisa) ou `fatal` (parada diagnosticada). A tabela por NID está no Anexo A de [04](../04-runtime-and-hle.md).
   - A allowlist de módulos carregáveis vem do manifesto da variante, e não de uma lista fixa no código.
   - Todo stub é identificável: nome e NID aparecem no log.
   - Todo stub conta chamadas, que entram no histograma.
   - Um stub pode ser marcado como "pesquisa", mas essa marcação **não é aceita** como solução final para um caminho obrigatório.
   - É proibido devolver "sucesso" indiscriminadamente.
4. **Dependência de rede no fluxo offline:** precisa ser investigada, não ignorada. Exemplo: a inicialização do sceNet no boot.

## Validação

Pelos testes TEST-RT-* do doc 04:
- boot e campanha sem nenhum `Missing HLE import`;
- histograma sem stubs "pesquisa" no caminho obrigatório;
- carregar um módulo desconhecido gera parada diagnosticada.

## Situação (2026-10-07)

Os 7 PRX da Sony são atendidos por HLE; rede e USB respondem "sem adaptador" (Infrastructure e Ad Hoc mostram o diálogo nativo de WLAN desligada). Cobertura medida: 0 imports faltantes e 0 PCs não registrados na varredura das 14 missões.
