# ADR-0005 — Identificação semântica da HUD

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [08-hud-and-textures](../08-hud-and-textures.md)

## Contexto

- **Objetivo:** ligar e desligar elementos da HUD um a um, sem alterar a lógica do jogo e sem afetar outros widgets que compartilham o mesmo atlas.
- **Ainda não feito:** inventário dos elementos reais.
- **Candidato a investigar:** os 30 arquivos de `RUN/UI/*.ZDB`, ainda não decodificados.

## Decisão

1. **Abordagem preferida:** hooks semânticos nas rotinas do jogo que desenham cada elemento.
   - As rotinas são identificadas por engenharia reversa e registradas por variante.
   - Com o elemento oculto, a rotina continua atualizando o estado; só o desenho é suprimido.
2. **Fallback:** classificação de draw calls GE no passe 2D.
   - Combina hash da textura, região UV, geometria, estado de blend e contexto.
   - Correspondências ambíguas são **rejeitadas**, e o elemento fica marcado como "não suportado".
3. **Proibido:**
   - esconder um atlas inteiro;
   - usar uma textura transparente global;
   - cobrir com um retângulo preto;
   - suprimir mudanças de estado (depth, stencil, blend) necessárias a outros passes.
4. **Elementos não mapeados** aparecem na UI como **não suportados**, nunca como toggles falsos.

## Validação

- Cada toggle é testado isolado e todos são testados juntos, comparando capturas (TEST-HUD-*).
- Os testes incluem elementos que compartilham textura.

## Situação (2026-10-07)

Implementado pela identificação semântica dos módulos `HMOD` e de seus Show/Hide nativos ([08](../08-hud-and-textures.md) §B2.1), não por textura nem por draw: 7 elementos com toggle, presets ORIGINAL/MINIMAL/NO HUD (§B6.1) e presets vindos de mods.
