# ADR-0010 — Versionamento e publicação em `dists/`

Status: **aceito** (implementado em `scripts/publish_dist.ps1`, 2026-10-07) · Data: 2026-10-05 · Relacionados: [11-packaging](../11-packaging.md)

## Decisão

**Formato da versão**
- `dists/v<major>.<minor>.<patch>[-<prerelease>]/`, seguindo SemVer.
- A versão e a maturidade vêm dos gates efetivamente aprovados, não de exemplos.

**Fluxo**
1. Build em `out/build/<config>`.
2. Staging em `out/staging/<versão>`, montado a partir da allowlist.
3. Validação.
4. Cálculo de `checksums.sha256`, sempre por último.
5. Promoção para `dists/<versão>`.

**Promoção**
- Lock exclusivo em `out/staging/.publish.lock`, criado em modo exclusivo; a promoção falha se o lock já existir.
- Se `dists/<versão>` já existir, a promoção é recusada. Não existe flag de sobrescrita.
- Mesmo volume (caso atual: C:, NTFS): `rename` do diretório de staging, que é atômico dentro do mesmo volume NTFS.
- Volumes diferentes:
  1. copiar para `dists/.<versão>.partial`;
  2. verificar os checksums;
  3. fazer o `rename`.
  
  Em caso de falha, remover **apenas** o `.partial` criado pelo próprio processo.

**Releases anteriores**
- O publicador nunca abre releases anteriores para escrita, nem os move ou apaga.
- Remover um release exige pedido explícito e específico do usuário.

**Builds experimentais**
- Recebem rótulo de pré-release (`-alpha.N`).
- O README e o `validation-report.md` listam os gates ainda não aprovados.

## Validação

Pelos testes TEST-PKG-001 a TEST-PKG-010 (docs 10 e 11): duas versões coexistindo, colisão recusada, falha simulada sem deixar resíduo e checksums.

## Registro de remoções

- **2026-12-14, `dists/v1.0.0`:** removida a pedido explícito do usuário. Esse pacote nunca foi publicado; foi rebatizado como `v0.70.0` (gerada do código atual pelo publicador, [11 §6.5](../11-packaging.md)).
- **Nomes no GitHub:** a tag e o asset usam o nome curto pedido pelo usuário (`v0.70`, `sft-0.70.zip`); a pasta em `dists/` mantém o SemVer completo (`v0.70.0`).
