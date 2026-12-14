# 📂 SOCOM FTB — Estrutura local e distribuições versionadas

Adendo para uma sessão que já recebeu o planejamento anterior. Atualize somente as decisões de workspace, caminhos, builds e distribuições conforme este documento. Preserve as demais metas e todo trabalho existente.

O mesmo contrato já está integrado ao `PROMPT-PLANEJAMENTO.md` desta revisão. Não é necessário executar o planejamento duas vezes.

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
