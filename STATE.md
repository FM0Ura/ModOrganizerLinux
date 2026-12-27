# Estado do projeto

> Atualize este arquivo ao fim de cada tarefa, checkpoint ou decisão. O plano de cada fase continua sendo a fonte dos detalhes; aqui fica só o "onde estamos".

**Última atualização:** 2026-10-31
**Fase atual:** Modlists, parte 1 (núcleo + `.mo2list`) — implementada no branch `modlists-parte1`, aguardando o [teste manual](docs/testing/modlists-manual-checklist.md) (ver [Modlists, parte 1 — progresso](#modlists-parte-1--progresso)) · **Antes:** 6 — Fase 6a — Stellar Blade (merge no `main` em 2026-10-25, a pedido do usuário, com o [teste manual](docs/testing/phase6a-manual-checklist.md) ainda pendente; ver [Fase 6a — progresso](#fase-6a--progresso)); a Fase 6b (Nexus Collections) tem spec, sem plano · **Anterior:** Fase 5 — Distribuição (merge no `main` em 2026-10-25 pelo PR #11; falta o passo 7 do [teste manual](docs/testing/phase5-manual-checklist.md), atualização entre duas releases publicadas) · Fase 4 (4b a 4e) ✅ concluída em 2026-10-24 (merge no `main` pelos PRs #3 a #9). O que os testes acharam fica para depois da Fase 5: [Pendências por fase](#pendências-por-fase), "Testes manuais de 2026-10-24"
**Branch principal:** `main` (Fases 1 a 4e; `fase-2-vfs-fuse`, `fase-3-steam-proton`, `fase-4a-nexus` e os branches de `fase-4b-loot` a `fase-4e-bsa` foram integrados; `claude/serene-maxwell-1dyrbg` é o antigo branch da Fase 1). **Branch da Fase 4b:** `fase-4b-loot` (a partir de `main`; PR #3). **Branch da Fase 4c.1:** `fase-4c1-plugins` (a partir de `fase-4b-loot`; worktree `../ModOrganizerLinux-4c1` enquanto o MO2 do usuário roda pelo checkout principal). **Branch da Fase 4c.2:** `fase-4c2-pendencias` (a partir de `fase-4c1-plugins`; worktree `../ModOrganizerLinux-4c2`). **Branch da Fase 4c.3:** `fase-4c3-ferramentas` (a partir de `fase-4c2-pendencias`; worktree `../ModOrganizerLinux-4c3`). **Branch da Fase 4d.1:** `fase-4d1-python` (a partir de `fase-4c3-ferramentas`; worktree `../ModOrganizerLinux-4d1`). **Branch da Fase 4d.2:** `fase-4d2-basic-games` (a partir de `fase-4d1-python`; worktree `../ModOrganizerLinux-4d2`). **Branch da Fase 4e:** `fase-4e-bsa` (a partir de `fase-4d2-basic-games`; worktree `../ModOrganizerLinux-4e`)

## Repositório

Tudo fica em [`FM0Ura/ModOrganizerLinux`](https://github.com/FM0Ura/ModOrganizerLinux): build, CI, testes, docs, o app em `deps/modorganizer` e as demais dependências em `deps/`. O fork [`FM0Ura/modorganizer`](https://github.com/FM0Ura/modorganizer) (`bb46b18`) foi incorporado em 2026-10-15 e não recebe mais mudanças.

## Modlists, parte 1 — progresso

Spec: [`docs/superpowers/specs/2026-10-28-modlists-design.md`](docs/superpowers/specs/2026-10-28-modlists-design.md) (substitui a spec da 6b) · Plano: [`docs/superpowers/plans/2026-10-31-modlists-parte1-nucleo-mo2list.md`](docs/superpowers/plans/2026-10-31-modlists-parte1-nucleo-mo2list.md) · Checklist manual: [`docs/testing/modlists-manual-checklist.md`](docs/testing/modlists-manual-checklist.md) · Guia do usuário: [`docs/user/pt-BR/modlists.md`](docs/user/pt-BR/modlists.md)

**Status:** parte 1 implementada (Tasks 1 a 12) no branch `modlists-parte1` (a partir de `main` 80754ca), **aguardando o teste manual**; nenhum item do checklist foi marcado. O PR vai para `main` por fast-forward.

Entregue: modelo do plano e JSON; marcadores de caminho e verificação de vazamento; pacote `.mo2list` (ZIP com limites e verificação de conteúdo nativo); modo lote nos instaladores (`installer_quick`, `installer_bundle`, `uibase`); gravação e reaplicação de escolhas de FOMOD (`installer_fomod`); exportação (coletor, janela, MD5 com cancelamento); importação (planejamento, fila de downloads guiados, import pendente retomável, instalador em lote, janelas de revisão e resumo); associação do `.mo2list` no Linux (abrir pelo gerenciador de arquivos, com o MO2 aberto ou não).

**Revisão final (2026-11-01, `final-review.md` do ledger):** corrigidos os cinco itens importantes e três menores. A importação não duplica mais os executáveis que a instância já tem (mesmo programa, argumentos e pasta de trabalho: o jogo, o SKSE... que o plugin do jogo adiciona); eles vão para "Executables already present" no resumo, sem mesclar. Se o usuário trocar de perfil durante os downloads, o instalador volta ao perfil de destino antes de instalar e de aplicar ordem, plugins, INIs e executáveis; se o perfil foi apagado, a importação para e o registro fica. Só uma importação por vez: `busy()` também conta a preparação (destino, revisão, perguntas e a retomada). O export recusa, antes das somas de verificação, um pacote com um arquivo de 4 GiB ou mais, ou com 4 GiB − 64 MiB ou mais no total (o `QZipWriter` não tem Zip64); os limites do leitor caíram para 4 GiB por entrada e no total. O MD5 e as cópias de arquivos da importação (e a cópia do pacote) rodam fora da thread da interface, com progresso. Menores: o instalador grava o arquivo da Nexus no mod (`addInstalledFile`) depois de cada instalação em lote; mods incluídos e manuais recebem a versão da lista no `meta.ini` (§5.2); teste de ida e volta export → pacote → import (`ExportBuilder.RoundTripThroughThePackage`).

**Pendências adiadas que vale saber** (detalhes no ledger `.superpowers/sdd/2026-10-31-modlists-parte1-nucleo-mo2list/progress.md`, linhas "minor (deferred)"):

- ~~`fromJson` do plano não verifica o tipo dos contêineres; `versionChoices` não é verificado como objeto~~ (feito em 2026-12-27, branch `fix-modlists`). `fromJson(toJson(Plan{}))` falha por nome de cabeçalho vazio.
- ~~Verificação de vazamento: não pega a forma Wine do home (`Z:\home\...`), barras duplas de `QSettings` nem prefixos como `abc/home/x`; a restauração de `Z:%MARKER%` não tem borda à esquerda~~ (feito em 2026-12-27, branch `fix-modlists`: o home é procurado com qualquer separador, repetido ou não, e no meio de um caminho maior).
- Pacote: pastas vazias ficam após uma entrada recusada. ~~Arquivos extraídos com modo 0600; sobra `.mo2list-tmp-*` se o MO2 morrer na extração~~ (feito em 2026-12-27, branch `fix-modlists`: a extração seguinte para a mesma pasta remove as sobras).
- Instalador em lote: pacote com vários arquivos (bundle) falha e vai para "Install manually"; mod sem ids da Nexus no bundle pode não casar o `fileKey`; separador do usuário pode ser tratado como próprio na retomada; downloads removidos/pausados esperam; mensagens do lote afetam os downloads do usuário próprio.
- FOMOD: o botão voltar ainda alcança a página 0 escondida no modo interativo; grupo obrigatório todo "NotUsable" grava vazio e a reaplicação falha alto.
- Exportação: a janela reconstrói a prévia a cada tecla; o `overwrite` conta como mod; INI só decodifica UTF-8; `bundledText` lê o arquivo (até 2 MiB) antes da checagem de NUL; vazamento de executável listado duas vezes; segredos em argumentos de executável não são filtrados (a janela mostra a linha de comando para o autor conferir); `SecretEnvDropped` não nomeia a variável.
- Importação: `ExitModOrganizer` ignorado; sem teste de `CommandLine`. ~~Sem limpeza se a cópia do pacote falha após criar a instância; argumento `.mo2list` inexistente tratado como nome de executável~~ (feito em 2026-12-27, branch `fix-modlists`). Na revisão, os executáveis que o destino já tem ficam separados, e o total a baixar não conta os downloads reaproveitados nem os mods mantidos (2026-12-27, branch `fix-modlists`).
- Importação (Tasks 5, 7, 8, 9): a contagem de FOMOD (`idx`) segue a ordem de exibição depois de ordenar, e o Vortex pode usar a ordem do XML (parte 2); `findReusableDownload` recalcula o MD5 sem necessidade; a contagem de movidos da Task 8 conta a mais e o nome `freePath` é impreciso; em `runDeferred` a ordem de execução e a conexão que mantém a fila viva no desmonte (Task 9) ficam para revisar.
- `DirectoryCreator` no Linux divide o caminho em `\` e não cria pastas (já existia antes; inofensivo, porque `OrganizerCore::bootstrap` cria as pastas no primeiro início).
- Caminhos de interface sem teste automático (o checklist manual os cobre).

**Riscos aceitos** (rulings do ledger):

- Uma única entrada enorme de um `.mo2list` malicioso ainda pode esgotar a memória (o `QZipReader::fileData` pode inflar além do tamanho declarado; só nega serviço, importação iniciada pelo usuário). Limitar de verdade exige um inflate próprio com zlib.
- Executáveis importados podem ser maliciosos: mitigado pela seção "Executable content" da revisão (binário, argumentos, pasta e ambiente, com confirmação explícita), pela regra de que o binário fique em pastas do jogo/instância/`mods`/`overwrite`, pela lista permitida de variáveis de ambiente e porque a importação nunca executa nada.
- Um `.mo2list` legítimo com `:` no nome de um arquivo incluído é recusado (mais estrito que o pedido); uma variável de ambiente necessária cujo nome contenha `KEY`/`TOKEN`/... é descartada na exportação (o autor a recria); links simbólicos em mods do usuário não são exportados; uma lista que precisa de variáveis fora da lista permitida as perde (ficam no resumo).
- Mod de várias partes na importação em lote vai para "Install manually" mesmo quando o instalador reconheceria o anterior (importações são instalações novas).
- Uma modlist de 4 GiB ou mais (ou com um arquivo incluído de 4 GiB) ainda não pode ser exportada: o `QZipWriter`/`QZipReader` do Qt não têm Zip64, e um writer próprio fica para a parte 2.
- Uma troca de perfil feita pelo usuário durante a importação é desfeita (o perfil de destino volta a ser o atual); um lançador da lista idêntico a um da instância, mas com outro ambiente, não é adicionado.
- A revisão da importação não mostra `steamAppId` nem `proton` dos executáveis; as varreduras da pasta de downloads estão duplicadas (`downloadCandidates`/`candidatesIn`, com flags diferentes); cada arquivo incluído é extraído inteiro na memória.
- Edições dentro da pasta de um mod da Nexus não vão no pacote (spec §6.4); FOMOD só grava escolhas de mods instalados depois desta versão.

## Fase 6a — progresso

Spec: [`docs/superpowers/specs/2026-10-25-phase6a-stellar-blade-design.md`](docs/superpowers/specs/2026-10-25-phase6a-stellar-blade-design.md) (a Fase 6b, Nexus Collections, tem a [spec própria](docs/superpowers/specs/2026-10-25-phase6b-nexus-collections-design.md)) · Plano: [`docs/superpowers/plans/2026-10-25-phase6a-stellar-blade.md`](docs/superpowers/plans/2026-10-25-phase6a-stellar-blade.md) · Checklist manual: [`docs/testing/phase6a-manual-checklist.md`](docs/testing/phase6a-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Plugin do jogo `games/game_stellarblade.py` no `basic_games` (arquivo nosso, não do upstream): app ID 3489700, pasta de dados na raiz do jogo, saves de `AppData/Local/SB/Saved/SaveGames` (não por perfil) e os `.ini` do perfil de `Saved/Config/WindowsNoEditor` | ✅ | `a91d3a3`, `6873424` |
| 2 | `StellarBladeModDataChecker`: completa caminhos já estruturados; `.pak`/`.ucas`/`.utoc` soltos em `SB/Content/Paks/~mods`; mods do UE4SS em `SB/Binaries/Win64/ue4ss/Mods/<mod>`; `dwmapi.dll` em `SB/Binaries/Win64` e `UE4SS.dll` em `SB/Binaries/Win64/ue4ss`; lixo descartado; `.exe` ou conteúdo não reconhecido, instalação manual. Um mod de `LogicMods` sem a pasta cai em `~mods` (o usuário move) | ✅ | `c7d7ff4`, `021bb5f`, `c40bd40`, `388568a` |
| 3 | `mods.txt`/`mods.json` do UE4SS gerados no perfil antes de cada execução (padrões do UE4SS, as pastas `ue4ss/Mods` dos mods ativos e o `Keybinds` por último) e mapeados para `SB/Binaries/Win64/ue4ss/Mods/` (o `mods.txt` dos mods não vale); `IPluginFileMapper` | ✅ | `281e2e8`, `858e792`, `0e99e1c`, `0e54857` |
| 4 | Documentação (README, `deps/README.md`, ROADMAP, STATE), checklist e `./build.sh --tests` completo | ✅ | `c336efb`, `861bb38`, `ce78fca`, `16223be` (correções da revisão final) e este commit |
| 5 | Teste manual no Bazzite ([`docs/testing/phase6a-manual-checklist.md`](docs/testing/phase6a-manual-checklist.md)) | ⚪ pendente | — |

O UE4SS usa a DLL proxy `dwmapi.dll` declarada como biblioteca forçada pelo plugin (2026-12-27, branch `fix-games-linux`). O README marca o Stellar Blade como "implemented, manual test pending" até a tarefa 5.

## Fase 4e — progresso

Spec: [`docs/superpowers/specs/2026-10-24-phase4e-bsa-design.md`](docs/superpowers/specs/2026-10-24-phase4e-bsa-design.md) · Plano: [`docs/superpowers/plans/2026-10-24-phase4e-bsa.md`](docs/superpowers/plans/2026-10-24-phase4e-bsa.md) · Checklist manual: [`docs/testing/phase4e-manual-checklist.md`](docs/testing/phase4e-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | `libbsarchpp` 1.0.7 e `boost-ext/di` v1.3.2 no build (alvo `libbsarchpp`, `build/libbsarchpp/`, com um `config.cmake.in` próprio, porque o do upstream chama `find_dependency` sem incluir a macro e redefine o `lz4::lz4`); `gsl-lite-devel tbb-devel` na imagem do container; com `--tests`, os testes do `libbsarchpp` que não pedem jogo e um projeto consumidor que cria e reabre um arquivo | ✅ | `5707fcd` |
| 2 | `bsapacker`: subtree (split `de1d783`, hash em `deps/README.md`), alvo no `build.sh`. Patches Linux em `deps/bsapacker`: `linux/include/libbsarch/` e `linux/bs_archive_auto.cpp` (o `libbsarch` sobre o `libbsarchpp`, só o construtor de 7 argumentos, uma thread), `src/CMakeLists.txt` (as linhas do Windows em `if (WIN32)`; no Linux, `libbsarchpp`, `linux/`, sem os `BSArchive*.cpp` e `CXX_VISIBILITY_PRESET default`, porque o `cmake_common` esconde os símbolos e só alguns cabeçalhos do upstream usam `BSAPACKER_EXPORT`, o que o executável de testes precisa para ligar), `CMakeLists.txt` (`linux/tests`) e `src/TextureArchiveBuilder.cpp` (DirectXTex e o corpo do `DDSCallback` em `#ifdef _WIN32`). Correções de teste que valem em toda plataforma: `MockOrganizer.h` segue o `IOrganizer` atual (o do upstream não compilava contra o `deps/uibase`) e o teste do New Vegas dá nome ao arquivo (`plugin.esp`; quebrado no upstream em qualquer plataforma). A revisão pediu que um arquivo já existente fique intacto quando nada é gravado | ✅ | subtree (`297fa8b`, `af27c2d`), `867aef3`, `4fff653`, `61fe90f`, `f22a1e8`, `c15cf37`, `40e3e85` |
| 3 | Todos os formatos, DDS e erros: ida e volta do `bs_archive_auto` em TES3, TES4, FO3, SSE, FO4, FO4dds, SF e SFdds (comprimidos e sem compressão), lidos de volta pelo `libbsarchpp` e, onde ele lê, pelo `bsatk`; nomes não ASCII, pacote vazio e destino sem permissão. Achado: o `libbsarchpp` 1.0.7 começa o nível do zlib em 0 (blocos sem compressão), e o `bs_archive_auto` passou a usar o nível 6 nos tipos zlib | ✅ | `780d621`, `91df3e5` |
| 4 | Documentação, checklist e ponto de controle de CI: README (seção "Criação de BSA/BA2" e pacotes do box), notas do `bsapacker` em `deps/README.md`, checklist, ROADMAP e STATE; `./build.sh --tests` completo verde em `91df3e5` + docs (`==> done`; `bsa_packer_tests` e `bsa_packer_linux_tests`: 50/50 no `ctest`, o plugin carrega no `plugin-load`, o smoke carrega os 30 plugins, e os testes ponta a ponta do VFS e do LOOT passam); o push e o PR dependem da autorização do usuário | ✅ | `31c87f2`, `e8e80d3`; checkpoints `c4b01e7`, `54491b9` |
| 4b | Revisão final do branch e rodada de correções: num `.bsa` (TES3 a SSE) os nomes vão em minúsculas, porque o `libbsarchpp` 1.0.7 calcula o hash da extensão na caixa original e o jogo não acharia `Cuirass.DDS`; arquivos sem extensão ficam de fora com aviso (um `docs/LICENSE` fazia o arquivo inteiro falhar); de nomes que só diferem na caixa, entra o primeiro; uma falha nomeia o arquivo (inclusive nomes fora do Latin-1). Documentação: a lista negra `blacklisted_files` não é aplicada com o valor padrão (defeito do upstream), jogos sem mapeamento no `bsapacker`, F5 e mod vazio no checklist, `openssl-devel` explícito na imagem. `./build.sh --only bsapacker --tests` verde (`bsa_packer_linux_tests`: 22 testes) | ✅ | `09a6179`, `c3948f6`, `fa335b8`; checkpoint `a4d7c92` |
| 4c | Pendências da revisão: o Morrowind (TES3) volta a gravar os arquivos sem extensão (só do Oblivion ao Skyrim SE eles ficam de fora); o `readFile` lê o arquivo inteiro de uma vez, pelo tamanho, em vez de caractere a caractere; o checklist (item 4) manda marcar o mod vazio com **Ignore missing data**, sem o que o diálogo não o lista; README e STATE: nos jogos sem mapeamento o upstream só esconde as pastas (nenhum plugin), e no Morrowind não cria plugin. `./build.sh --only bsapacker --tests` verde (`bsa_packer_linux_tests`: 23 testes) | ✅ | este commit e o checkpoint `[windows-ci]` que o segue |
| 5 | Teste manual no Bazzite ([`docs/testing/phase4e-manual-checklist.md`](docs/testing/phase4e-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4d.2 — progresso

Spec: [`docs/superpowers/specs/2026-10-21-phase4d2-basic-games-design.md`](docs/superpowers/specs/2026-10-21-phase4d2-basic-games-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4d2-basic-games.md`](docs/superpowers/plans/2026-10-21-phase4d2-basic-games.md) · Checklist manual: [`docs/testing/phase4d2-manual-checklist.md`](docs/testing/phase4d2-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Spike do LSLib no Linux (sem commits de código): `dotnet Divine.dll` falha no Linux, o `TryToValidatePath` do LSLib usa `System.Uri` e um caminho Unix `/…` vira URI relativa, então toda ação sai com código 134. Decisão do usuário: a ordem de carga do BG3 fica para depois; spec e plano atualizados | ✅ | `1eda1e8` (spec e plano) |
| 2 | `mobase.utils.steamApp(app_id)` (só no Linux): o `steam::findApp()` do `uibase` exposto ao Python | ✅ | `d088285` |
| 3 | `basic_games`: subtree (hash em `deps/README.md`), alvo no `build.sh`, `find_games()` da Steam preguiçoso por app ID e as outras lojas vazias, teste com Steam falsa; a revisão pediu registrar o app ID da Steam que casa com o caminho do jogo no Linux, pular no Linux o módulo de jogo que falhou ao importar e nenhum bytecode na árvore | ✅ | subtree (split `f1207d6`), `899cab0`, `910f763`, `7de498f`, `e71dca9`, `397e408`, `5a800c3`, `5daa851`, `b886fec` |
| 4 | Pastas do usuário (`%USERPROFILE%`, `%DOCUMENTS%` e a pasta de documentos padrão) no prefixo do Proton do app ID do jogo, com o fallback XDG e um aviso por jogo | ✅ | `11b3e5e`, `01b7b3b`, `bf250eb` |
| 5 | Baldur's Gate 3 sem o LSLib (nada é baixado nem executado no Linux, com um aviso uma vez por sessão) e o `-modlist` do `redMod.exe` do Cyberpunk 2077 como caminho `Z:` | ✅ | `3bafae0`, `e08fd29`, `e438ed2`, `2d226ba` |
| 6 | Documentação, checklist e ponto de controle de CI (inclui o merge de `fase-4d1-python` com a correção do CI da 4d.1 `742af0c`: plugin Python de arquivo único importa módulos vizinhos, a ordem de carga é a do sistema de arquivos; o CI do PR #7 falhara no `FNISPatches`, que importa o `FNISTool`) | ✅ README (seção "Plugins Python"), checklist, ROADMAP, STATE e as notas de `deps/README.md`. Revisão final do branch: 0 críticos, 1 importante (mods com DLL proxy precisam de `WINEDLLOVERRIDES`, agora documentado) e 10 menores; correções revisadas sem pendências; `./build.sh --tests` completo verde em `5d31789`; PR #8 contra `fase-4d1-python` (2026-10-24) | `8e888d6` (merge), `a7db81a`, correções `a7db81a..5d31789` (`5d31789` é o `[windows-ci]`) |
| 7 | Teste manual no Bazzite ([`docs/testing/phase4d2-manual-checklist.md`](docs/testing/phase4d2-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4d.1 — progresso

Spec: [`docs/superpowers/specs/2026-10-21-phase4d1-python-design.md`](docs/superpowers/specs/2026-10-21-phase4d1-python-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4d1-python.md`](docs/superpowers/plans/2026-10-21-phase4d1-python.md) · Checklist manual: [`docs/testing/phase4d1-manual-checklist.md`](docs/testing/phase4d1-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Pacotes Python/pybind11/PyQt6 na imagem do container e `cmake_common` no Linux (versão do Python, PyQt6 e `pyuic6`/`pylupdate6` do sistema), com teste no `cmake-smoke` | ✅ | `03c99be`, `f74612c`, `1e17493` |
| 2 | `plugin_python`: subtree, proxy (`dladdr`, `libpython` com `RTLD_GLOBAL`), runner e `mobase` no Linux, alvo no `build.sh` e teste de importação do `mobase`; o pybind11 3 exigiu uma correção do caster de holder em `shared_cpp_owner.h` | ✅ | subtree `plugin_python` (split `baf0920`), `87ca46e`, `bba44ba`, `33f4c0a` |
| 3 | Runner isolado (`PyConfig` isolada e `sys.path` filtrado), testes de integração (inclusive o do isolamento, que prova `~/.local` e `PYTHONPATH` invisíveis) e o aviso no painel de diagnóstico quando o Python inicia mas não importa `mobase`/PyQt6 (pedido da revisão) | ✅ | `a2f64f0`, `c332833`, `41b5930`, `0e2ccb8` |
| 4 | Os seis plugins Python (`preview_dds`, `form43_checker`, `script_extender_plugin_checker`, `tool_configurator`, `installer_wizard`, `fnistool`): subtrees (hashes em `deps/README.md`), alvos no `build.sh`, patches Linux e teste de carga | ✅ | seis subtrees, `cb2f180`, `1acfc27`, `d286b7f`, `d23e755`, `37fc47d`, `5681d61`, `25bb2d0`, `fd32632`, `99eacdd` |
| 5 | Smoke: os plugins Python são carregados pelo aplicativo; fixture do BAIN com wizard | ✅ | `e0f150b` |
| 6 | Documentação, checklist e ponto de controle de CI | ✅ README (seção "Plugins Python" e pacotes de build), checklist, ROADMAP e STATE; o push e o PR dependem da revisão final e da autorização do usuário | este commit |
| 7 | Teste manual no Bazzite ([`docs/testing/phase4d1-manual-checklist.md`](docs/testing/phase4d1-manual-checklist.md)) | ⚪ pendente | — |
| 8 | Correções da revisão final: no Linux o proxy carrega o `libpython` e o runner em tempo de execução (`dlopen`; o runner exporta `mo2_create_python_runner`), então um Python ausente vira o aviso do painel em vez de impedir a carga do proxy; o `build.sh --tests` confere que o `plugin_python.so` não depende de nenhum dos dois; `pyuic6`, `pylupdate6` e `sip-module` do sistema antes dos do `~/.local/bin`; checklist (fechar o MO2, box sem PyQt6, `sys.path` sob o `$HOME`) | ✅ | `a77d2b5`, `7ea9b1d`, `70ca1c2`, este commit |

## Fase 4c.3 — progresso

Spec: [`docs/superpowers/specs/2026-10-21-phase4c3-ferramentas-design.md`](docs/superpowers/specs/2026-10-21-phase4c3-ferramentas-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4c3-ferramentas.md`](docs/superpowers/plans/2026-10-21-phase4c3-ferramentas.md) · Checklist manual: [`docs/testing/phase4c3-manual-checklist.md`](docs/testing/phase4c3-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Regra dos caminhos comum (`virtualizedPaths`, em `virtualizedpaths.h`), com o Windows usando-a | ✅ | `fbd20ae` |
| 2 | O Linux roda programas de `mods/` pelo `Data` virtual (só com VFS e com o mod do binário ativo); vfs-e2e `tool-exe` | ✅ | `8b61d10`, `6133e77`, `1902980` (a revisão pediu que o perfil aberto, em memória, decida se o mod está ativo, por causa da gravação adiada da `modlist.txt`) |
| 3 | xEdit de outros jogos: fixtures `SteamGames` e correções de detecção no `game_bethesda` | ✅ | `4269a8e`, `b2f2635`, `035164d`, `7ca99ea`, `b62fb03`, `73d2486`, `7151e0a`, `926ae89`, `1b45f04` (os testes falharam primeiro, 7 de 30: no Linux o `GameGamebryo::parseSteamLocation()` não olhava nas bibliotecas da Steam e agora usa o módulo de descoberta (`steam::findApp`), o que corrigiu o Starfield e tornou detectáveis o Fallout 3 GOTY e o Fallout 76; Skyrim VR, Fallout 4 VR, Enderal, Fallout New Vegas (inclusive a edição `enplczru`) e Enderal SE tinham um `identifyGamePath()` que só lia o registro do Windows e agora também olham nas bibliotecas da Steam no Linux; no Enderal SE o `initializeProfile()` junta as pastas do AppData e do jogo com "/" no Linux, onde o upstream as concatenava sem separador; a tabela dos testes não precisou de mudança, o My Games já estava no prefixo certo nos dez jogos) |
| 4 | Documentação, checklist e ponto de controle de CI | ✅ README (seção "Ferramentas"), checklist, ROADMAP e STATE; o push e o PR dependem da revisão final e da autorização do usuário | este commit |
| 5 | Teste manual no Bazzite ([`docs/testing/phase4c3-manual-checklist.md`](docs/testing/phase4c3-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4c.2 — progresso

Spec: [`docs/superpowers/specs/2026-10-20-phase4c2-pendencias-design.md`](docs/superpowers/specs/2026-10-20-phase4c2-pendencias-design.md) · Plano: [`docs/superpowers/plans/2026-10-20-phase4c2-pendencias.md`](docs/superpowers/plans/2026-10-20-phase4c2-pendencias.md) · Checklist manual: [`docs/testing/phase4c2-manual-checklist.md`](docs/testing/phase4c2-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Timeouts do VFS testáveis: `MO2_VFS_TIMEOUT_MS` só encurta o timeout do mount (R2) | ✅ | `0060c51` |
| 2 | Reconferência assíncrona das raízes deixadas montadas (R1) | ✅ | `5090625` |
| 3 | Helper travado com programa observado: a raiz fica como montada e o helper só é morto quando o mount some (P7) | ✅ | `9460c09` |
| 4 | Sem tela, mensagem clara e código de saída 1 antes da `QApplication` (P1) | ✅ | `54aa961`, `d129e7c` (smoke "without a display") |
| 5 | INIs de arquivos e da invalidação de BSA ignorando maiúsculas (I1, I2) | ✅ | `d385b5a` |
| 6 | Documentação, checklist e ponto de controle de CI | ✅ docs e checklist (pendências P2 a P5 da Fase 2, nota de SSH no README); o ponto de controle de CI, o push e o PR dependem da revisão final e da autorização do usuário | este commit |
| 7 | Teste manual no Bazzite ([`docs/testing/phase4c2-manual-checklist.md`](docs/testing/phase4c2-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4c.1 — progresso

Spec: [`docs/superpowers/specs/2026-10-20-phase4c1-cpp-plugins-design.md`](docs/superpowers/specs/2026-10-20-phase4c1-cpp-plugins-design.md) · Plano: [`docs/superpowers/plans/2026-10-20-phase4c1-cpp-plugins.md`](docs/superpowers/plans/2026-10-20-phase4c1-cpp-plugins.md) · Checklist manual: [`docs/testing/phase4c1-manual-checklist.md`](docs/testing/phase4c1-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | `tests/plugin-load`: tipos de plugin `preview`, `tool`, `diagnose` e `plugin`; configurações | ✅ | `3ce2c41` |
| 2 | `installer_bain` e `installer_bundle` (subtrees + alvos no `build.sh`) | ✅ | `3bdecfa` |
| 3 | `preview_base` e `preview_bsa` | ✅ | `9f2d3d4`, `b4c7567` (`bsatk` com código independente de posição, necessário para ligá-lo aos plugins), `778402f` |
| 4 | `bsa_extractor` | ✅ | `e992baa`, `32fcbe9` |
| 5 | `diagnose_basic` (sem a checagem de atributos NTFS no Linux) | ✅ | `819f84e`, `64fd32a` |
| 6 | `check_fnis` | ✅ | `2241fd5`, `6ca8659`, `9ec0e72` (correção de um bug do upstream: `waitForApplication` recebia o ponteiro do código de saída como `refresh`) |
| 7 | `tool_inieditor` e `tool_inibakery` | ✅ | `ce3c4b4`, `fb7b1a2` (o `tool_inibakery` não precisou de patch) |
| 8 | Smoke: todo plugin instalado é carregado pelo aplicativo | ✅ | `136e471` |
| 9 | Documentação e checklist | ✅ docs e checklist; o push e o PR dependem da revisão final e da autorização do usuário | este commit |
| 10 | Correções da revisão final: INIs do perfil ignorando maiúsculas e reparo dos INIs vazios (`game_bethesda`), pasta `__MO_Saves` dos saves locais, `Profile::absoluteIniFilePath()` ignorando maiúsculas (app), separadores nos padrões do `check_fnis` e na árvore do `preview_bsa`, docs e checklist (itens 8 a 10) | ✅ | `62fe2cf`, `9d6b312`, `36c9bc5`, `0ecbf34`, `0d45c7e` |
| 11 | Teste manual no Bazzite ([`docs/testing/phase4c1-manual-checklist.md`](docs/testing/phase4c1-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4b — progresso

Spec: [`docs/superpowers/specs/2026-10-18-phase4b-loot-design.md`](docs/superpowers/specs/2026-10-18-phase4b-loot-design.md) · Plano: [`docs/superpowers/plans/2026-10-18-phase4b-loot.md`](docs/superpowers/plans/2026-10-18-phase4b-loot.md) · Checklist manual: [`docs/testing/phase4b-manual-checklist.md`](docs/testing/phase4b-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | `mo2-vfs`: pedido `kill` | ✅ | `9b6e8c3` |
| 2 | Build do libloot 0.29.5 | ✅ | `a91371c`, `8a14c1d` |
| 3 | `lootcli`: pasta de dados e download com libcurl | ✅ | `d371e8e`, `3a7a7fe` |
| 4 | `lootcli`: executável no Linux | ✅ | `2c44af7`, `81a5292` |
| 5 | `tests/loot-e2e` | ✅ | `cce9fb2`, `8b09add` |
| 6 | `VfsConnector::kill` | ✅ | `31c0d76` |
| 7 | Helpers `loot_linux` | ✅ | `310d9b0` |
| 8 | LOOT roda o `lootcli` pelo `mo2-vfs` | ✅ | `928be58`, `37804a3` (o segundo corrige um bug do upstream em `Loot::processStdout`: uma linha não reconhecida repetia para sempre) |
| 9 | Documentação, checklist e ponto de controle de CI | ✅ docs e checklist; o push e o CI dependem da autorização do usuário | `6aade61` |
| 10 | Teste manual no Bazzite ([`docs/testing/phase4b-manual-checklist.md`](docs/testing/phase4b-manual-checklist.md)) | ⚪ pendente | — |

## Fase 4a — progresso

Spec: [`docs/superpowers/specs/2026-10-18-phase4a-nexus-nxm-keyring-design.md`](docs/superpowers/specs/2026-10-18-phase4a-nexus-nxm-keyring-design.md) · Plano: [`docs/superpowers/plans/2026-10-18-phase4a-nexus-nxm-keyring.md`](docs/superpowers/plans/2026-10-18-phase4a-nexus-nxm-keyring.md) · Checklist manual: [`docs/testing/phase4a-manual-checklist.md`](docs/testing/phase4a-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Build: `libsecret`, `gnome-keyring` e `dbus-daemon` no container; wrapper do Secret Service | ✅ | `1504f94`, `7eb0f49` |
| 2 | MO2: credenciais (Nexus e Steam) guardadas no Secret Service | ✅ | `ab639fb` |
| 3 | MO2: arquivo `.desktop` e decisão do handler `nxm` | ✅ | `16ccd1c` |
| 4 | MO2: registro do handler `nxm` com `xdg-mime` | ✅ | `439f936` |
| 5 | MO2: o Mod Organizer se registra para links `nxm://` | ✅ | `f67c374` |
| 6 | Smoke: um link `nxm://` de uma segunda invocação chega ao aplicativo em execução | ✅ | `a5d0495` |
| 7 | Documentação, checklist manual e ponto de controle de CI | ✅ docs, checklist e ponto de controle de CI; o push e o CI dependem da autorização do usuário | `7fb33a5` |
| — | Revisão final do branch + rodada de correções (id próprio do `.desktop`, `org.modorganizer.ModOrganizer2.nxm.desktop`, para não colidir com o instalador Wine do MO2; smoke e e2e sem o keyring real; aviso de login sempre enfileirado e `errno` nas falhas; `secret-service.sh` exige `PASSED`; checklist e docs) | ✅ | `08371e2`, `ea5d0b7`, `d0ba64f`, `2a0b8c4` |
| 8 | Teste manual no Bazzite ([`docs/testing/phase4a-manual-checklist.md`](docs/testing/phase4a-manual-checklist.md)) | ✅ aprovado pelo usuário em 2026-10-18 (itens 1–7, sem correções) | — |

## Fase 3 — progresso

✅ Concluída: teste manual aprovado e merge no `main` em 2026-10-18 (PR #1).

Spec: [`docs/superpowers/specs/2026-10-17-phase3-steam-proton-design.md`](docs/superpowers/specs/2026-10-17-phase3-steam-proton-design.md) · Plano: [`docs/superpowers/plans/2026-10-17-phase3-steam-proton.md`](docs/superpowers/plans/2026-10-17-phase3-steam-proton.md) · Checklist manual: [`docs/testing/phase3-manual-checklist.md`](docs/testing/phase3-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | `mo2-vfs`: pedido `spawn`, evento `exited`, sessão própria, stdout fechado | ✅ | `b1bdb44`, `330636d` |
| 2 | `mo2-vfs`: espera do `wineserver`, `status.processes`, `--list-mounts` | ✅ | `0897e00` |
| 3 | Ponto de controle: SKSE real no Bazzite (manual, com o usuário) | ✅ 2026-10-18: Proton Experimental via `umu-run`, `mo2-vfs` do branch rodando direto no host; `skse64_loader.exe` iniciou o `SkyrimSE.exe` (1.7.104, SKSE 2.3.1) e saiu; SKSE carregou pelo `Data` montado e respondeu a `getskseversion`; `exited` do `umu-run` (0) e `unmounted` 0,09 s depois, jogo já fechado; o grupo do `umu-run` cobriu o relançamento (a espera do `wineserver` foi só rede de segurança); a 1ª execução baixou o runtime `steamrt4` (~18 s). Spec §1.2 | — |
| 4 | `uibase`: parser de VDF público, `libraryfolders.vdf` refeito sobre ele | ✅ | `fa72f90` |
| 5 | `uibase`: descoberta da Steam (raízes, jogos, prefixos, Protons) | ✅ | `0251d4e`, `4fd8ec4` |
| 6 | `game_bethesda`: "My Games" e AppData dentro do prefixo | ✅ | `f00e082`, `6f08cd3` |
| 7 | MO2: ponte para o host (`vfsbridge_linux`, `MO2_VFS_BRIDGE`) | ✅ | `fbfc624`, `13e61cb` |
| 8 | MO2: `VfsConnector::spawn()`, `runningPrograms()`, códigos de saída, um `update` por execução | ✅ | `b710b90`, `898d9af` |
| 9 | MO2: `ProtonLauncher` (argv/env/cwd do lançamento) | ✅ | `674d40e`, `8ff9efa` |
| 10 | MO2: Proton e variáveis por executável (`ExecutablesList`, diálogo) | ✅ | `cee5347` |
| 11 | MO2: "Executar" pelo helper (`processrunner_linux.cpp`) | ✅ | `af36b65`, `c204628` |
| 12 | e2e: "Executar" de um `.exe` com um `umu-run` falso | ✅ | `8bcb72c`, `a7ce0c4` |
| 13 | Documentação, checklist manual e fechamento | ✅ docs (`docs: Phase 3 manual checklist, state and roadmap [windows-ci]`) | `6d9d166`, `10869e8` |
| — | Revisão final do branch + rodada de correções (mount deixado nunca é montado por cima, mesmo com helper novo do `spawn()`; tabela de mounts ilegível conta como montado; programa de uma ativação não roda sem o VFS se o helper se perdeu; docs do resultado da Task 3) | ✅ (CI verde e teste manual aprovado depois; ver o topo desta seção) | `79f9233`, `99d405b`, este commit |
| — | Teste manual (2026-10-18): SSEEdit sob Proton abortava com "Access denied" (código 5, plugins nunca carregavam) ao criar `Plugins.sseviewsettings` em `AppData/Local/Skyrim Special Edition`, raiz que só tem os mappings de arquivo do perfil e nenhuma camada de criação (`EROFS`). Corrigido: raiz só com mappings de arquivo grava na pasta real, como o USVFS (decisão de 2026-10-18); renomear sobre um destino de mapping de arquivo dá `EXDEV`. O pop-up "Not implemented" do SSEEdit é do Wine, não do MO2 (limitações conhecidas da Fase 3) | ✅ | `99ace0c`, `504bc0f` |
| — | Teste manual (2026-10-18): SSEEdit sob Proton abortava com "Error loading plugin list: EDirectoryNotFoundException" em `S:\steamapps\common\Skyrim Special Edition\Data\` (caminho que a Steam grava no registro do prefixo). Causa: o `S:` é o "game drive" do Proton, criado só com `STEAM_COMPAT_INSTALL_PATH` e `STEAM_COMPAT_LIBRARY_PATHS`, que o MO2 não passava (a Steam passa). Correção: o `ProtonLauncher` passa as duas, com caminhos canônicos como o host os vê (a pasta do jogo e o `steamapps` de cada biblioteca, a do jogo primeiro); verificado no sistema real, o `umu-run` cria `s:` → raiz da Steam e o jogo aparece em `S:\steamapps\common\`. Testes: 3 unitários (`WindowsExeArgv`, jogo em outra biblioteca, Steam por link simbólico) e o `probe-exe` do e2e | `deps/modorganizer` `ProtonLauncher`, `tests/vfs-e2e` |

### Critérios de pronto (spec da Fase 3, §10)

| Critério | Status |
|---|---|
| 1. Testes do §8 passam no CI Linux; CI Windows compilando | ✅ CI verde no PR #1 (merge em 2026-10-18); local: `./build.sh --tests` na distrobox com `MO2_REQUIRE_FUSE=1`, `cargo fmt --check` e `cargo clippy` verdes; Windows: o último commit do branch leva `[windows-ci]`. Desvio do §8: o teste unitário de `proton`/`environment` no `ExecutablesList` não existe (código do app fora do `organizer_tests`); coberto pelo `probe-exe` do e2e e por uma conferência da ida e volta pelo `QSettings` de valores com vírgula (registrado na spec) |
| 2. Checklist manual no Bazzite | ✅ [`docs/testing/phase3-manual-checklist.md`](docs/testing/phase3-manual-checklist.md) aprovado em 2026-10-18 (o ponto de controle do SKSE, Task 3, passou antes) |
| 3. `ROADMAP.md`, `STATE.md` e spec geral (§3.2) atualizados | ✅ (Task 13 e rodada de correções; §1.2 da spec com o resultado da Task 3) |

## Fase 2 — progresso

Spec: [`docs/superpowers/specs/2026-10-15-phase2-vfs-fuse-design.md`](docs/superpowers/specs/2026-10-15-phase2-vfs-fuse-design.md) · Plano: [`docs/superpowers/plans/2026-10-15-phase2-vfs-fuse.md`](docs/superpowers/plans/2026-10-15-phase2-vfs-fuse.md) · Checklist manual: [`docs/testing/phase2-manual-checklist.md`](docs/testing/phase2-manual-checklist.md)

| # | Tarefa | Status | Commits principais |
|---|---|---|---|
| 1 | Esqueleto do crate `mo2-vfs`, alvo de build, sonda FUSE no CI | ✅ | `34991ed` |
| 2 | Normalização de nomes e raízes de mapeamento | ✅ | `8b6d1eb`, `7485bc2`..`370b997` |
| 3 | Camadas e árvore mesclada | ✅ | `04c3472`..`c1d91df` |
| 4 | Operações de arquivo na árvore (whiteouts, rename) | ✅ | `209b234`..`ad670de` |
| 5 | FUSE: caminho de leitura | ✅ | `0917d57` |
| 6 | FUSE: caminho de escrita | ✅ | `4b5c5b2`..`4307085` |
| 7 | Sessão de mount, `update` a quente, estado de limpeza | ✅ | `ea5d96f`..`eddb032` |
| 8 | Protocolo de linhas, observação de grupos de processos, modo de limpeza | ✅ | `a33f468`, `ef742b3` |
| 9 | Benchmarks do VFS | ✅ | `7b51395`..`43d6640` |
| 9b | Desempenho (varredura paralela, readdir linear, cache do kernel, passthrough) | ✅ | `906077c`..`b902ef3` |
| 10 | `LinuxVfsConnector` (cliente do `mo2-vfs`) | ✅ | `c3e1cf9`, `338d9cd`..`696598d` |
| 11 | "Executar" de programa nativo com o VFS | ✅ | `e72723c`..`d3bc372` |
| 12 | `fileMapping()` extraído e testado (pendência da Fase 1) | ✅ | `94a5495`..`a29d5f0` |
| 13 | Teste ponta a ponta com programa nativo | ✅ | `b9b4f89` |
| 14 | Varredura de pastas: `EINTR`, links simbólicos (pendência) | ✅ | `56ee791` |
| 15 | FILETIME e INI consolidados (pendência) | ✅ | `db9fc72`..`6fcaa7b` |
| 16 | Guard de CI contra leituras de tamanho da plataforma nos saves (pendência) | ✅ | `332d016` (+ `bad2cf1`) |
| 17 | Smoke test até a janela principal (pendência) | ✅ | `75497c2`..`822d68c` |
| 18 | Documentação, checklist manual e fechamento | ✅ docs; revisão final do branch + rodada de correções (`7ded04e`..`1fee876`); checkpoint de CI | `3248e6f`..`1fee876` |

### Critérios de pronto (spec da Fase 2, §10)

| Critério | Status |
|---|---|
| 1. Testes da §8 passam no CI Linux; CI Windows continua verde | 🚧 Linux verde nos checkpoints: [#38828968997](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/38828968997) (sonda FUSE), [#39026042925](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/39026042925) (suíte Rust como root, protocolo, 53/53), [#39049120299](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/39049120299) (organizer 66/66, e2e); final do branch: Linux [#39067367446](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/39067367446) (tudo como root: Rust, organizer, smoke até a janela principal, e2e); Windows: commit `[windows-ci]` deste fechamento |
| 2. Checklist manual no Bazzite | ✅ aprovado pelo usuário em 2026-10-17 (instância `fase2-teste`, Skyrim SE real, terminal de teste `xterm`); itens 0–8 ok, com as observações em "Pendências por fase → Antes do merge / Fase 2" |
| 3. Metas de desempenho registradas | ✅ [`benchmarks/results/2026-10-phase2-vfs.md`](benchmarks/results/2026-10-phase2-vfs.md): mount 916 ms (primeira execução a frio: 2972 ms), update 906 ms, `readdir` 0,84x do nativo, `open`+`read` 3,36x (meta de 2x **não atingida**: um round trip de OPEN por arquivo; passthrough recusado sem `CAP_SYS_ADMIN`) |
| 4. Pendências da §9 resolvidas | ✅ (Tasks 12 a 17) |
| 5. `ROADMAP.md`, `STATE.md` e spec geral atualizados | ✅ (esta tarefa) |

## Fase 1 — progresso

| # | Tarefa | Status |
|---|---|---|
| 1 | Dependências em `deps/` via subtree | ✅ |
| 2 | Container, `build.sh`, CI Linux | ✅ |
| 3 | `cmake_common` com GCC | ✅ |
| 4 | 7-Zip 26.01 como `7z.so` | ✅ |
| 5 | `archive` no Linux | ✅ |
| 6 | `uibase` no Linux | ✅ |
| 7 | `bsatk`, `esptk`, `lootcli`, `dds-header` | ✅ |
| 7b | Dependências refixadas no `master` do upstream | ✅ |
| 8 | CMake Linux do app + CI Windows | ✅ |
| 9 | Varredura de pastas nativa + árvore de dados | ✅ |
| 10 | Processos, shell, atalhos `.desktop`, métricas | ✅ |
| 11 | `VfsConnector` + execução desativada | ✅ |
| 12 | Compilação completa + smoke test | ✅ |
| 13 | Plugins `game_bethesda` + instaladores | ✅ |
| 14 | Benchmark de refresh (linha de base) | ✅ |
| 15 | Checklist manual + README | ✅ |
| — | Revisão final do branch + correções | ✅ |

### Critérios de pronto (spec §4.8)

| Critério | Status |
|---|---|
| 1. `build.sh` gera o app a partir de container limpo | ✅ (CI Linux) |
| 2. Checklist manual aprovado no Bazzite | ✅ aprovado pelo usuário em 2026-10-15 |
| 3. CI Linux e Windows verdes | ✅ Linux [#27](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/38806338290)/[#28](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/38807459345); Windows [#15](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/38810512689) (fork `bb46b18` contra deps do upstream — ver pendência dos `deps/`) |
| 4. Linha de base de desempenho registrada | ✅ [`benchmarks/results/2026-10-phase1-baseline.md`](benchmarks/results/2026-10-phase1-baseline.md) |
| 5. Nenhum `windows.h` fora de código só-Windows | ✅ |

## Pacote para o teste manual

Fase 4e (PR #9): o pacote é o `install/` do worktree `../ModOrganizerLinux-4e` (`./build.sh` na distrobox `mo2-run`), que contém as Fases 4b a 4e, porque os branches são empilhados; o box precisa do pacote `tbb` (README). Checklist: `docs/testing/phase4e-manual-checklist.md`, depois de `phase4b-…` a `phase4d2-…`.

Fases 4b a 4d.2 (PRs #3 a #8, empilhados): um só build cobre todas, porque cada branch contém os anteriores. O pacote é a compilação local do worktree `../ModOrganizerLinux-4d2` (`./build.sh` na distrobox `mo2-run`, resultado em `install/` do worktree, com o `mo2-vfs` em `install/bin/` e o `lootcli` em `install/bin/loot/`), iniciada pelo box (com `python3 python3-pyqt6`); ou o artefato `mo2-linux-install` de um run Linux verde do PR #8 (restaure a permissão de execução de `bin/ModOrganizer` e `bin/mo2-vfs`). Ordem dos checklists: `docs/testing/phase4b-manual-checklist.md`, `phase4c1-…`, `phase4c2-…`, `phase4c3-…`, `phase4d1-…` e `phase4d2-…` (NieR:Automata, Cyberpunk 2077 e Baldur's Gate 3 rodados ao menos uma vez pela Steam, para o prefixo do Proton existir).

(Fase 4a, já no `main`: checklist em `docs/testing/phase4a-manual-checklist.md`.)

(Fase 3, já no `main`: checklist em `docs/testing/phase3-manual-checklist.md`.)

(Fase 2: use o artefato `mo2-linux-install` do último run Linux verde do branch `main`; ele traz o `mo2-vfs` ao lado do executável. Checklist em `docs/testing/phase2-manual-checklist.md`.)

Fase 1: Artefato `mo2-linux-install` da [execução Linux #28](https://github.com/FM0Ura/ModOrganizerLinux/actions/runs/38807459345) (passo a passo no README, seção Bazzite; checklist em `docs/testing/phase1-manual-checklist.md`).

## Próximos passos

0. Modlists, parte 1: teste manual do usuário ([checklist](docs/testing/modlists-manual-checklist.md)), PR para `main` (fast-forward) e depois a parte 2 (Collections, spec §7).
1. CI do PR #8 (Linux e Windows pelo `[windows-ci]`); os PRs #3 a #7 estão com os dois CIs verdes. Fase 4e: CI do PR #9 (`fase-4e-bsa` → `fase-4d2-basic-games`), Linux e Windows (`[windows-ci]`).
2. Testes manuais do usuário, na ordem 4b → 4c.1 → 4c.2 → 4c.3 → 4d.1 → 4d.2 → 4e, com o build da 4e (seção acima) e **com o MO2 iniciado pelo box**; o da 4e é `docs/testing/phase4e-manual-checklist.md`.
3. Merges no `main` na ordem PR #3 → #8 (e o da 4e depois), cada PR redirecionado ao `main` depois do merge do anterior; as specs passam a "aprovada; implementada".
4. Fase 5 (distribuição): merge no `main` (PR #11); falta o passo 7 do teste manual (atualização entre duas releases publicadas). Fase 6a: merge no `main` (PR #10); falta o teste manual.
5. Resolver a pendência de compilar os `deps/` com nossos patches no Windows.

## Limitações conhecidas da Fase 4e

- Só o Skyrim SE é o alvo da validação (teste manual pendente). Morrowind, Oblivion, Fallout 3, Fallout: New Vegas, Skyrim LE, Enderal, Enderal SE, Fallout 4 e Starfield (os jogos que o `bsapacker` mapeia, `src/NexusId.h` e `ArchiveBuilderFactory`) são suportados, não validados num jogo: só pelos testes automáticos de ida e volta. Para os outros jogos (as edições VR, os jogos do `basic_games`) a ferramenta não grava nenhum arquivo nem plugin, mas, com `hide_loose_assets` ligado, o upstream ainda esconde as pastas.
- ~~A lista negra `blacklisted_files` não é aplicada com o valor padrão~~ **Corrigido (2026-12-27, branch `fix-python-plugin-compat`):** a lista é separada por `;` ou espaços, sem diferenciar maiúsculas, ao empacotar e ao esconder; um `;` no fim ou a lista vazia faziam o `hide_loose_assets` não esconder nada.
- Num `.bsa` (Morrowind a Skyrim SE), os nomes são gravados em minúsculas (o `libbsarchpp` 1.0.7 calcula o hash da extensão na caixa original e o jogo procura o nome em minúsculas); do Oblivion ao Skyrim SE, um arquivo sem extensão fica de fora, com o aviso `<arquivo> is not packed into <arquivo>: it has no extension` (o `libbsarchpp` o toma por uma pasta e não o grava; o Morrowind o grava); de dois arquivos cujos nomes só diferem em maiúsculas e minúsculas (possível num sistema de arquivos que as distingue), só o primeiro entra, com aviso.
- Um nome com caractere fora do Latin-1 (por exemplo `€`, `’`, CJK) faz o arquivo falhar (os formatos gravam um byte por caractere); o log nomeia o arquivo (`failed to write archive <caminho>: <nome no arquivo>: the name has a character outside Latin-1`).
- Um arquivo acima de 4 GiB não é criado: o `libbsarchpp` recusa (o xEdit cria). O `bsapacker` já divide em vários arquivos acima de 2 GiB (4 GiB para texturas), então só um arquivo único maior que isso falha; o motivo vai para o log (`failed to write archive <caminho>: <mensagem>`, aviso), o arquivo parcial é apagado e o arquivo não é listado como criado.
- Os arquivos LZ4 (Skyrim SE, Enderal SE, Starfield com DDS) não são idênticos byte a byte aos do xEdit (o `libbsarchpp` usa um LZ4 atual); o jogo os lê.
- Empacotar sem nada a empacotar (mod vazio, só arquivos na raiz do mod, num `.bsa` do Oblivion ao Skyrim SE só arquivos sem extensão, ou um mod do Fallout 4/Starfield sem texturas) não cria nada e só aparece no log em nível de depuração (`no files to pack into <caminho>`); um arquivo existente com esse nome é mantido.
- O empacotamento usa uma thread (o modo com threads do `libbsarchpp` muda a ordem dos dados).
- Defeitos do `libbsarchpp` 1.0.7 contornados (nenhuma issue aberta, decisão do usuário): o construtor de criação de 4 argumentos deixa o objeto sem inicializar (só o de 7 é usado); o nível do zlib começa em 0 (blocos sem compressão; o `bs_archive_auto` usa 6 nos tipos zlib); `extractFileData` destrava um lock que só é travado com threads (EPERM ao ler FO4dds/SFdds sem threads; só leitura, o MO2 lê com o `bsatk`, e os testes abrem o leitor com threads); o pacote CMake dele precisou de um `config.cmake.in` nosso. Os testes `Fast.*` do `libbsarchpp` estão comentados no upstream e o `ctest` dele exclui a verificação de suítes não instanciadas do gtest (as suítes por jogo pedem os dados do jogo).
- Os arquivos novos de `deps/bsapacker/linux/` saem com CRLF no checkout, pelo `.gitattributes` do subtree (inofensivo).
- O `libbsa_packer.so` precisa do `libtbb` (pacote `tbb`), do `liblz4`, do `libz` e do Qt6Concurrent do Qt do sistema do box.
- No Windows o `bsapacker` continua no `libbsarch`; o código Windows do subtree não é compilado no CI (o CI do Windows só compila `deps/modorganizer`).
- Valem as limitações das Fases 1 a 4d.2.

## Limitações conhecidas da Fase 4d.2

- Só a Steam: GOG, Epic, EA Desktop e Origin não existem no Linux; as lojas devolvem `{}` e o log registra uma vez que só a Steam é suportada.
- Só NieR:Automata, Cyberpunk 2077 e Baldur's Gate 3 foram validados (fixtures e, depois do teste manual, no Bazzite). Os demais jogos do `basic_games` ficam "detectados, não validados".
- **Ordem de carga do BG3 (`modsettings.lsx`) não é gerada no Linux:** o `Divine.dll` do LSLib rejeita caminhos Unix (spike da Task 1); nada é baixado nem executado e o usuário recebe um aviso uma vez por sessão (instalação e execução do jogo); as ferramentas "Check For LsLib Updates" e "Reparse Pak Metadata" avisam toda vez que são usadas. Um `modsettings.lsx` feito à mão no perfil continua sendo mapeado para o prefixo do jogo.
- ~~Mods com DLL proxy precisam de `WINEDLLOVERRIDES` por executável~~ **Corrigido (2026-12-27, branch `fix-games-linux`):** as bibliotecas forçadas habilitadas do executável (`executableForcedLoads` do plugin ou **Force load libraries**) viram `WINEDLLOVERRIDES=<dll>=n,b` em `proton::makeLaunch()`; o valor escrito em **Environment** vence para a mesma DLL. NieR:Automata (`dinput8.dll`) e Stellar Blade (`dwmapi.dll`) passaram a declarar a sua. Falta conferir à mão num jogo (CET, UE4SS ou FAR sem a variável).
- Stellar Blade não tem plugin no `basic_games`.
- O caminho `Z:` do `-modlist` do `redMod.exe` do Cyberpunk 2077 não é canonicalizado para o host: funciona porque o `/home` do host é `/var/home` (o mesmo diretório visto de dentro do box); um caminho privado do box não valeria para o Proton do host.
- O `dotnet-runtime-8.0` foi instalado no box `mo2-run` só para o spike do LSLib e não é necessário (`sudo dnf remove dotnet-runtime-8.0`); a imagem do container não mudou.
- O código Windows do `basic_games` não é compilado nem executado no CI.
- Valem as limitações das Fases 1 a 4d.1.

## Limitações conhecidas da Fase 4d.1

- Os plugins Python só funcionam onde o Python 3.14 e o PyQt6 do Fedora existem: o box `mo2-run` com `python3 python3-pyqt6`. O Python e o PyQt6 dentro do pacote ficam para o AppImage da Fase 5. Sem os pacotes (ou com outra versão do Python no box), o MO2 abre sem os plugins Python e o painel de diagnóstico mostra "Python could not be loaded" com o comando `sudo dnf install python3 python3-pyqt6`; se o próprio `libpython3.14` falta, o aviso diz também que o build espera o Python 3.14 (outra versão exige recompilar o MO2). O proxy carrega o `libpython` e o runner em tempo de execução, por isso o aviso aparece em vez de uma falha de carga do `plugin_python.so` (verificado na revisão final com um proxy descartável apontando para um `libpython` inexistente).
- Pacotes Python RPM do box podem encobrir as dependências que um plugin fixa pelo `pip` na própria pasta: o `installer_wizard` acrescenta o seu `lib/` ao fim do `sys.path` (`site.addsitedir`), então um `python3-antlr4-runtime` ou `python3-chardet` instalado no box teria precedência. Hoje nenhum dos dois está no box; o `antlr4` do Fedora tem a mesma versão (4.13.2), o `chardet` não (6.0 contra 5.2.0 fixado pelo plugin).
- Um locale C/POSIX (sem UTF-8) não é tratado nem testado (o proxy passa os caminhos ao Python como os bytes do sistema de arquivos, supostos UTF-8); o box usa `pt_BR.UTF-8`.
- Não há teste automático de um fechamento limpo do MO2 com o Python carregado (o smoke encerra o MO2 por `SIGTERM`); é o passo manual do item 1 do checklist (fechar pelo menu, `crash.log` vazio).
- O Python do MO2 é isolado: não lê `PYTHONPATH` nem as variáveis `PYTHON*` e não enxerga `~/.local` nem `/usr/local`; plugins que dependam de pacotes do usuário não os acham (as dependências próprias de um plugin vão para a pasta dele, pelo `pip install --target`, e o build precisa de rede para isso).
- Os patches dos plugins Python (fnistool, installer_wizard, script_extender_plugin_checker, tool_configurator) só são testados pelo carregamento (smoke); o comportamento em execução é coberto pelo checklist manual.
- `KnownFolder` (módulo `mobase`) tem 10 pastas no Linux, as de `win32compat.h`; um plugin que use as demais recebe `AttributeError`.
- O código Windows destes subtrees não é compilado no CI (o CI do Windows só compila `deps/modorganizer`).
- Uma segunda inicialização do proxy depois de uma falha na inicialização do Python no mesmo processo volta sem o `mobase` (o desenho do upstream: "never re-initialize").
- O `basic_games` não fez parte desta fase (ver a Fase 4d.2).
- Valem as limitações das Fases 1 a 4c.3.

## Limitações conhecidas da Fase 4c.3

- Com o mod do binário desativado, o programa roda da pasta do mod, com um aviso no log (o Nemesis então mostra o erro 1008).
- Execuções sem o sistema de arquivos virtual rodam o programa da pasta do mod, sem a reescrita dos caminhos.
- O Pandora 5.0.0-beta ignora o argumento `-o`: a saída vai para o `overwrite`.
- O xEdit de outros jogos só tem cobertura por fixtures (`SteamGames`): nenhum outro jogo Bethesda foi testado de verdade.
- O jogo precisa ter rodado uma vez pela Steam para o prefixo e o registro `Installed Path` existirem.
- No Linux, Enderal e Enderal SE só são detectados com o loader do SKSE na pasta do jogo (é o `binaryName()` do plugin).
- O Fallout 3 GOTY (22370) é detectável, mas não está na tabela dos testes.
- Valem as limitações das Fases 1 a 4c.2.

## Limitações conhecidas da Fase 4c.2

- ~~Um `DISPLAY` definido mas inalcançável (ex.: `:0` sem servidor X) ainda aborta na Qt ("could not connect to display"); só a falta das variáveis é detectada.~~ Corrigido em 2026-12-26 (branch `fix-startup-messages`): mensagem que diz quais servidores foram tentados.
- Um helper que para de responder com programas rodando só é morto quando o mount dele some; se ele nunca desmontar, o mount fica até o usuário fechar os programas e usar `fusermount3 -uz` (o "Unlock" não o libera), e o refresh fica adiado até lá. Num distrobox, encerrar o helper encerra também o processo do host, não só o cliente do contêiner (2026-12-26, branch `fix-unlock-wait`).
- Com um programa ainda usando o VFS, desbloquear ou fechar o MO2 não espera mais pelo desmonte (2026-12-26, branch `fix-unlock-wait`).
- No modo host (MO2 no box, o uso normal no Bazzite), matar o helper travado mata só o cliente `distrobox-host-exec`: o `mo2-vfs` do host só recebe EOF (spec da Fase 3, §1.2) e, se estiver parado (`SIGSTOP`) ou travado, continua vivo no host depois que o mount some, até ser encerrado à mão (`pkill -x mo2-vfs` no host).
- "Executar" sem VFS com um helper travado ainda descarta o helper travado sem matá-lo (o destrutor espera até 5 s e o deixa rodando), como antes.
- Valem as limitações das Fases 1 a 4c.1.

## Limitações conhecidas da Fase 4c.1

- A checagem de atributos de arquivo NTFS (oculto, sistema, comprimido, esparso) do `diagnose_basic` não existe no Linux: a opção `check_fileattributes` não é registrada.
- O modo externo do `tool_inieditor` abre o INI com o `xdg-open` e ignora a opção "associated" (abrir × editar); sem `xdg-open` a falha só é registrada no log.
- ~~A pré-visualização de DDS fica indisponível até o plugin de pré-visualização DDS (Python, Fase 4d): o `preview_base` sempre pula `dds`.~~ Resolvido na Fase 4d.1 (`preview_dds`).
- O `check_fnis` só vale para o Skyrim (LE) (`gameDependency("Skyrim")`, como no upstream) e fica inativo no Skyrim SE; só foi exercitado pelo teste de carga, e a execução do FNIS pelo Proton depende de o usuário usar o FNIS no Skyrim LE (item 7 do checklist, opcional).
- Na primeira abertura do perfil com esta versão, os INIs do perfil que as versões anteriores criaram vazios (ou só com `[Launcher] bEnableFileSelection=1`) são substituídos por cópias dos INIs do prefixo (ou do INI padrão do jogo); um INI do perfil deixado vazio de propósito também é substituído.
- `installer_omod` e `installer_fomod_csharp` (C++/CLI e .NET) e o `bsapacker` (Fase 4e) ficam de fora.
- Valem as limitações das Fases 1 a 4b.

## Limitações conhecidas da Fase 4b

- As listas de plugins dos INIs (`sTestFile`, Oblivion/Fallout 3/NV) não são lidas fora do Windows (spec §1.3).
- Na distrobox o `lootcli` roda no host e usa as bibliotecas Qt6Core, Boost.Locale 1.90 e libcurl de lá (o `build.sh` confere a lista).
- Só o Skyrim SE foi testado.
- O portão do `build.sh` confere só os nomes das bibliotecas (`NEEDED`) do `lootcli`, não as versões dos símbolos: o `lootcli` compilado na distrobox exige `Qt_6.11` e `GLIBCXX_3.4.32` (versões do box hoje). Se o Qt ou o GCC do box passarem à frente dos do host Bazzite, o `lootcli` falha no host (o erro aparece no diálogo do LOOT); a Fase 5 (AppImage) elimina isso.
- Valem as limitações das Fases 1 a 4a, menos "Sem LOOT".

## Limitações conhecidas da Fase 4a

- Carteira trancada (KWallet/GNOME Keyring): a interface espera o prompt de desbloqueio do Secret Service (a libsecret é síncrona).
- Uma instalação do MO2 trata todos os links `nxm://` (a última registrada).
- Navegador personalizado (Settings, Nexus): `%1` é a URL, passada num único argumento e sem shell; sem `%1` o comando roda sem a URL; um comando inválido só registra a falha no log. No distrobox, roda no host.
- Links `modl://` só são registrados pelo botão das configurações gerais (o MO2 não pergunta ao abrir, como o `nxmhandler.exe` faz no Windows), e só com endereços `https://`.
- Com o MO2 fechado, um link `nxm://` abre a última instância usada.
- Sem Secret Service, as credenciais ficam só em memória até fechar o MO2 (aviso único; nada vai para o disco).
- Valem as limitações das Fases 1 a 3, menos "Logins ... só em memória" e o `nxm://` de "Sem LOOT, ...".

## Limitações conhecidas da Fase 3

- Jogo e ferramenta ao mesmo tempo no mesmo prefixo não são suportados (verbo `waitforexitandrun` do `umu`; a interface do MO2 fica travada durante a execução).
- O VFS e os programas rodam no host: programas que só existem dentro do container `mo2-run` não executam pelo MO2. Sem `distrobox-host-exec` no `PATH` (em container), "Executar" falha com a causa e não monta nada; `MO2_VFS_BRIDGE=direct` escolhe o helper dentro do container (testes e quem tem a Steam por dentro).
- `umu-launcher` precisa estar no host (sem fallback para `proton run`); sem ele, "Executar" mostra "install umu-launcher on the host".
- Jogos que nunca rodaram pela Steam não têm prefixo: rode o jogo uma vez pela Steam ("has no Proton prefix yet").
- O `umu` cria o link `pfx/drive_c/users/<usuário> → steamuser` no prefixo da Steam (comportamento normal do `umu`, inofensivo).
- O mount só desmonta depois que o `wineserver` do prefixo sai (cerca de 3 s após o jogo fechar); um prefixo travado mantém o mount até o `wineserver` sair ou o usuário usar "Unlock".
- Cache de diretórios do Wine após um `update` a quente do VFS: não testado.
- O `S:` do Proton (game drive) depende de o `umu-run` achar um ponto de montagem entre a pasta do jogo e `/`: ele só mantém a lista `STEAM_COMPAT_LIBRARY_PATHS` nesse caso. Biblioteca da Steam direto no sistema de arquivos raiz, fora de `/var/home` ou de outro mount, faz o `umu` descartar a lista e o `S:` não é criado (ferramentas como o SSEEdit, que leem o caminho do jogo do registro, não acham o jogo).
- SKSE real (`skse64_loader.exe`): verificado no ponto de controle da Task 3 com o `mo2-vfs` direto no host; pela ponte `distrobox-host-exec` (MO2 no box), só no teste manual. Só o Skyrim SE e o SSEEdit são o escopo testado; Flatpak e outros discos só com fixtures; demais jogos Bethesda só compilam; xEdit de outros jogos, BodySlide e Nemesis/Pandora ficam para a Fase 4.
- `.bat`/`.cmd` com caminho Unix contendo espaços em `umu-run cmd /c`: não verificado sob o Wine (checklist).
- Prefixo criado com o MO2 aberto (jogo rodado pela Steam pela primeira vez): os jogos Bethesda passam a usar "My Games" do prefixo no próximo "Executar", sem reiniciar; até lá a interface mostra as pastas XDG. INIs e saves das pastas XDG não são movidos. Se outro programa ainda usa o VFS montado, o "Executar" falha até ele fechar. No Starfield, um programa que esteja dentro de um mod só recebe o caminho novo no segundo "Executar".
- SSEEdit sob Proton mostra um pop-up "Not implemented" ao abrir: é a limitação de OLE do RichEdit do Wine na janela de texto inicial (`EOleException` em `TfrmRichEdit.BuildTOC`), não o MO2; contorno: `protontricks 489830 riched20`.
- Valem as limitações das Fases 1 e 2, menos "Executar" só para programas nativos e "My Games"/AppData em pastas XDG (agora no prefixo, com volta às pastas XDG quando não há prefixo).

## Limitações conhecidas da Fase 2

(Fase 2; "Executar" de `.exe` e o mount invisível para a Steam do host foram resolvidos na Fase 3.)

- ~~"Executar" só funciona para programas Linux nativos; `.exe`/Proton continuam com o aviso da Fase 3.~~ (resolvido na Fase 3; teste manual aprovado em 2026-10-18)
- ~~O MO2 roda no distrobox `mo2-run`: o mount FUSE existe só no namespace de montagem do container e **não** é visto pela Steam do host. O `findmnt` do host não o mostra; confira dentro do box.~~ (resolvido na Fase 3: o mount é feito no host)
- Só há mount enquanto um programa roda (monta ao executar, desmonta quando o último grupo observado termina); a aba Data e o refresh continuam usando a árvore nativa.
- Enquanto há mount ativo, o refresh de mods fica adiado e roda quando o VFS desmonta; trocar de perfil nesse período mostra a lista nova com a árvore antiga até desmontar.
- `open`+`read` fica em cerca de 3,4x o nativo (passthrough exige `CAP_SYS_ADMIN`); primeira montagem a frio, com os metadados fora do cache do kernel, leva cerca de 3 s.
- Se o `mo2-vfs` morrer durante a execução, o MO2 avisa só ao fim da execução; um `kill -9` deixa o mount órfão até reabrir o MO2 (que limpa).
- `updateForcedLibraries`, `executableBlacklist`, `spawnDelay` e afins do USVFS são ignorados no Linux.
- Mantém as limitações da Fase 1 abaixo, menos "Sem VFS".

## Limitações conhecidas da Fase 1

- (Fase 1) Sem VFS: resolvido na Fase 2 para programas nativos e na Fase 3 para jogos Proton.
- ~~"Executar" mostra aviso; jogos e ferramentas não iniciam~~ (resolvido na Fase 3; teste manual aprovado em 2026-10-18).
- ~~Sem LOOT~~ (resolvido na Fase 4b), ~~sem criação de BSA~~ (resolvido na Fase 4e, pendente do teste manual), sem atualização automática, sem plugins Python, ~~sem `nxm://`~~ (resolvido na Fase 4a, pendente do teste manual) (Fase 4/5).
- ~~Logins do Nexus/Steam ficam só em memória (perdidos ao fechar)~~ (resolvido na Fase 4a: Secret Service; sem ele, só em memória).
- ~~"My Games"/"AppData" apontam para pastas XDG~~ (Fase 3 leva para o prefixo do Proton; sem prefixo, volta às XDG).
- Lixeira só funciona no mesmo sistema de arquivos da home; em outro disco a remoção falha sem apagar nada.
- Roda dentro de uma distrobox Fedora 44 (AppImage na Fase 5).

## Decisões tomadas

| Data | Decisão |
|---|---|
| 2026-10-14 | Ferramenta pública; código multiplataforma (Windows continua compilando) |
| 2026-10-14 | VFS = FUSE próprio em Rust; o restante do MO2 continua em C++ |
| 2026-10-14 | Jogos iniciados direto via Proton (`umu-run`); modificar arquivo de mod altera o original (como USVFS) |
| 2026-10-14 | Desktop Linux primeiro (Bazzite); Steam Deck depois; distribuição em AppImage |
| 2026-10-14 | Dependências do upstream em `deps/` via `git subtree`, acompanhando o `master` do upstream |
| 2026-10-15 | CI só em pontos de controle; CI Windows roda em commits com `[windows-ci]` ou manualmente |
| 2026-10-15 | Fase 1 concluída: teste manual aprovado no Bazzite |
| 2026-10-15 | Um repositório só: o fork `modorganizer` vira o subtree `deps/modorganizer` (commits do fork reaplicados) |
| 2026-10-15 | VFS como processo auxiliar (`mo2-vfs`), não biblioteca: sem Corrosion/`cxx`/`cbindgen`, o CMake do app não compila Rust; falha do VFS não derruba o MO2 |
| 2026-10-15 | Comunicação por JSON (uma linha por mensagem) em stdin/stdout do processo auxiliar, em vez de socket |
| 2026-10-15 | Arquivos originais do jogo protegidos: nunca apagados nem renomeados pelo VFS (excluir esconde até desmontar; renomear copia para a camada de criação); editar conteúdo continua alterando o original |
| 2026-10-15 | Fase 2 demonstra "Executar" com programas Linux nativos; `.exe`/Proton ficam para a Fase 3 |
| 2026-10-16 | Refresh de mods adiado enquanto há mount ativo (a árvore nativa mudaria por baixo do programa); roda ao desmontar |
| 2026-10-16 | Monta só ao executar e desmonta sozinho quando o último grupo de processos observado termina; limpeza de órfãos ao abrir o MO2 |
| 2026-10-17 | Metas de mount/update contam com cache de metadados quente; o valor a frio (~3 s) é registrado ao lado. Meta de `open`+`read` (2x) aceita como não atingida, com causa medida |
| 2026-10-17 | MO2 segue no distrobox `mo2-run` até a Fase 5; mounts de lá não chegam à Steam do host, então a Fase 3 deve rodar o `mo2-vfs` no host (`distrobox-host-exec`) ou antecipar o AppImage |
| 2026-10-17 | Fase 3: VFS e programas rodam **no host**; dentro do container `/home` e `/var/home` são mounts separados e o Wine só vê o VFS pelo mesmo caminho do mount (spike, spec §1.2). Programas que só existem no container deixam de poder ser executados pelo MO2 |
| 2026-10-17 | Fase 3: o `mo2-vfs` inicia o programa (pedido `spawn`, evento `exited`), em vez de só observar um pid: quem cria o processo o observa, e o grupo certo é acompanhado antes de qualquer corrida |
| 2026-10-17 | Fase 3: `umu-run` obrigatório, sem fallback para `proton run`; verbo padrão `waitforexitandrun`, então jogo e ferramenta no mesmo prefixo ao mesmo tempo não são suportados |
| 2026-10-17 | Fase 3: o mount só desmonta quando os grupos acompanhados terminaram **e** o `wineserver` do prefixo saiu (achado pelo `cwd` em `/tmp/.wine-<uid>/server-<dev>-<ino>`), por causa de programas que se relançam como o `skse64_loader.exe` |
| 2026-10-17 | Fase 3: o `umu` cria o link `<usuário> → steamuser` no prefixo da Steam; aceito (inofensivo), documentado no checklist |
| 2026-10-18 | Fase 3: `MO2_VFS_BRIDGE=auto\|direct\|host` escolhe onde roda o helper; em container sem `distrobox-host-exec` o MO2 não cai de volta para o mount no container (falha com a causa); `direct` é o que os testes automáticos e o e2e usam |
| 2026-10-18 | Fase 3: os argumentos do executável são divididos como a linha de comando do Windows (`QProcess::splitCommand`): aspas duplas agrupam e aspas simples são literais (um apóstrofo como em `Assassin's` não abre aspas) |
| 2026-10-18 | Fase 3: `compatToolName(app)` usa primeiro o `config.vdf` da instalação da Steam dona do jogo (entrada do appid, depois a `0`) e só depois as outras raízes; quem tem Steam nativa e Flatpak recebe o Proton da instalação certa |
| 2026-10-18 | Fase 3 (revisão final): um mount deixado por um helper perdido é limpo antes de qualquer mount novo, e nunca montado por cima, mesmo quando um "Executar" sem VFS iniciou um helper novo; tabela de mounts ilegível (`--list-mounts` falhou) conta como "ainda montado"; o programa de uma ativação não é iniciado se o helper se perdeu depois dela (erro em vez de rodar sem o VFS) |
| 2026-10-18 | Fase 3: o teste unitário de `proton`/`environment` no `ExecutablesList` previsto na spec (§8) ficou de fora (código do app fora do `organizer_tests`); coberto pelo `probe-exe` do e2e e por uma conferência da ida e volta pelo `QSettings` |
| 2026-10-18 | Fase 3: o aviso de "sem prefixo" no `game_bethesda` só vale para jogo instalado numa biblioteca da Steam e sem prefixo (appid vazio: sem busca nem log; app não instalado: `debug`); o custo de reler os arquivos da Steam a cada chamada foi aceito, sem cache |
| 2026-10-18 | Fase 3 (teste manual): numa raiz só com mappings de arquivo (ex.: `AppData/Local/<jogo>` com `plugins.txt`/`loadorder.txt`, e as raízes de "My Games" no mesmo caso), a pasta real age como camada de criação, como o USVFS: criar/`mkdir` vão para ela, excluir apaga de fato e renomear move dentro dela. Toda raiz com mapping de diretório mantém a proteção dos originais (decisão de 2026-10-15), mesmo sem camada de criação (o MO2 omite um `overwrite/` apagado; o `Data` continua `EROFS` então). Renomear sobre um destino de mapping de arquivo dá `EXDEV` (a cópia+exclusão grava no arquivo do perfil) |
| 2026-10-18 | Fase 3 (teste manual): o MO2 passa `STEAM_COMPAT_INSTALL_PATH` (pasta do jogo) e `STEAM_COMPAT_LIBRARY_PATHS` (`steamapps` de cada biblioteca, a do jogo primeiro) ao `umu-run`, como a Steam, para o Proton criar o `S:` que o registro do prefixo usa. Caminhos canônicos **como o host os vê** (`vfsbridge::hostCanonicalPath`, por `/run/host` quando o MO2 roda no distrobox, onde `/home` é mount e não link): o `umu` mantém a lista só se achar um ponto de montagem acima do caminho do jogo, e no host do Bazzite `/home` é link para `/var/home`. A primeira versão (`canonicalFilePath` dentro do box) não bastou no teste manual |
| 2026-10-18 | Fase 3: teste manual aprovado pelo usuário no Bazzite (MO2 no box `mo2-run` com a ponte `distrobox-host-exec`): Skyrim SE + SKSE e SSEEdit rodando com mods. Merge no `main` depois do checkpoint de CI (Linux + Windows) |
| 2026-10-18 | Fase 4a: teste manual aprovado pelo usuário no Bazzite (MO2 no box `mo2-run`, Firefox Flatpak, KWallet): itens 1–7 do checklist sem correções. Merge no `main` depois do checkpoint de CI (Linux + Windows) |
| 2026-10-18 | Fase 4a (checkpoint de CI): como root num container sem `CAP_IPC_LOCK` (o docker do CI), o `gnome-keyring-daemon` aborta ("error dropping process capabilities"); o `secret-service.sh` o inicia por `setpriv --inh-caps=-all --bounding-set=-all` quando roda como root. CI Linux (com `secret_service_integration` passando de fato) e Windows verdes; merge no `main` (PR #2) |
| 2026-10-18 | Fase 4b: libloot 0.29.5 compilado do código-fonte (tag, commit fixado); o `lootcli` enxerga os mods pelo `mo2-vfs` (`VfsConnector::spawn()`), no host quando o MO2 está na distrobox; pasta de dados do LOOT em Flatpak (`~/.var/app/io.github.loot.loot/data/LOOT`) se existir, senão `$XDG_DATA_HOME/LOOT` / `~/.local/share/LOOT`; masterlist baixada com libcurl (arquivo temporário, só substitui com HTTP 200); cancelar pelo novo pedido `kill` do `mo2-vfs`; Windows sem mudanças (`#ifdef _WIN32` / `#else`). Spec §1.1 |
| 2026-10-18 | Fase 4b: corrigido em `loot.cpp` (compartilhado com o Windows) um laço infinito do upstream em `Loot::processStdout`: uma linha do `lootcli` não reconhecida nunca era consumida e travava a thread do LOOT |
| 2026-10-18 | Fase 4b: o `lootcli` é ligado com `-Wl,--as-needed` e usa o toml++ só de cabeçalhos, então precisa apenas de bibliotecas do host (o `build.sh` confere a lista) |
| 2026-10-20 | Fase 4c dividida em 4c.1 (plugins C++), 4c.2 (pendências da Fase 2) e 4c.3 (ferramentas pelo VFS), um PR cada, em sequência: `fase-4c1-plugins` parte de `fase-4b-loot` e o PR mira o branch anterior até o anterior entrar no `main` |
| 2026-10-20 | Fase 4c.1 (spec §1.2): plugins importados com `git subtree add --squash` no `master` do upstream, patches no superprojeto (`deps/<plugin>: Linux: …`); a lógica dos plugins não muda, só chamadas Win32 vão para `#ifdef _WIN32` / `#else`; `diagnose_basic` sem a checagem de atributos NTFS no Linux (opção `check_fileattributes` não registrada); `tool_inieditor` externo por `shell::Open` (`xdg-open`), sem efeito da opção "associated"; `installer_omod`, `installer_fomod_csharp`, `bsapacker` e plugins Python fora desta subfase |
| 2026-10-20 | Fase 4c.1: o `bsatk` passa a ser compilado com código independente de posição (PIC), para ser ligado aos plugins `preview_bsa` e `bsa_extractor` (bibliotecas compartilhadas) |
| 2026-10-20 | Fase 4c.1: corrigido no `check_fnis` um bug do upstream: `waitForApplication` recebia o ponteiro do código de saída no lugar do parâmetro `refresh` |
| 2026-10-20 | Fase 4c.1, revisão final (decisão do usuário, opção A): corrigir nesta fase os INIs do perfil no Linux. O `game_bethesda` acha os INIs do prefixo e o INI padrão ignorando maiúsculas (`GameGamebryo::resolveIgnoringCase()`, identidade no Windows) e restaura os INIs do perfil vazios ou só com `[Launcher] bEnableFileSelection=1` (nunca outro conteúdo) ao abrir o perfil (`onProfileChanged`, dentro do plugin, sem gancho novo no app) e antes de executar; o INI dos saves locais e a pasta `__MO_Saves` também; no app, `Profile::absoluteIniFilePath()` ignora maiúsculas no Linux |
| 2026-10-20 | Fase 4c.1 desenvolvida em um worktree separado (`../ModOrganizerLinux-4c1`), para não tocar o `install/` do checkout principal, de onde o MO2 do usuário está rodando |
| 2026-10-20 | Fase 4c.2: escopo (decisão do usuário): pendências 1–5 e 7 da Fase 2, follow-ups de INI da 4c.1 e as vizinhas R1/R2; raízes deixadas montadas reconferidas a cada 5 s por `--cleanup` + `--list-mounts` assíncronos (nunca desmonta mount de helper vivo); helper travado com programa observado deixa a raiz como montada e só é morto quando o mount some; sem tela, mensagem e código 1 antes da `QApplication`; INIs de arquivos e da invalidação de BSA resolvidos ignorando maiúsculas no ponto central. Desenvolvida no worktree `../ModOrganizerLinux-4c2` |
| 2026-10-21 | Fase 4c.3: escopo (decisão do usuário): ferramentas reais testadas no Skyrim SE; xEdit de outros jogos só com fixtures; spike antes da spec |
| 2026-10-21 | Fase 4c.3 (abordagem A): programa com binário ou pasta de trabalho em mods/ roda do Data virtual também no Linux, por reescrita dos caminhos antes do spawn (sem relançar o MO2), só com VFS e com o mod do binário ativo; regra comum ao Windows em virtualizedpaths.h |
| 2026-10-21 | Fase 4c.3 (testes da Task 3, falharam 7 de 30): no Linux o `GameGamebryo::parseSteamLocation()` passa a usar a descoberta da Steam (`steam::findApp`, sob `#ifndef _WIN32`), o que corrige a detecção do Starfield e torna detectáveis o Fallout 3 GOTY e o Fallout 76; Skyrim VR, Fallout 4 VR, Enderal, Fallout New Vegas e Enderal SE ganham um `identifyGamePath()` que também olha nas bibliotecas da Steam no Linux; no Enderal SE o `initializeProfile()` junta o AppData e a pasta do jogo com "/" no Linux (o Windows mantém a linha do upstream) |
| 2026-10-21 | Fase 4d dividida em 4d.1 (runtime `plugin_python` e os seis plugins Python pequenos) e 4d.2 (`basic_games`, com a detecção pela Steam e pelo Proton), um PR cada, empilhados como na 4c: `fase-4d1-python` parte de `fase-4c3-ferramentas` |
| 2026-10-21 | Fase 4d.1 (abordagem A, decisão do usuário): Python 3.14, pybind11 e PyQt6 do Fedora, na imagem do container e no box `mo2-run` (um só Qt no processo); o `pip` só instala dependências próprias de plugin na pasta do plugin. Além dos cinco pacotes previstos, o build precisa de `sip6` (gera o `sip.h` do `pybind11-qt`) e `gmock-devel` (testes do `plugin_python`); os pacotes foram instalados no box com o OK do usuário |
| 2026-10-21 | Fase 4d.1: isolamento com `PyConfig_InitIsolatedConfig` e `sys.path` filtrado por `filterSysPath` à biblioteca padrão do sistema, ao `lib-dynload` e ao `<base_prefix>/lib64\|lib/python3.14/site-packages`, mais as pastas do MO2; no Fedora o `sysconfig` aponta o `platstdlib` para `/usr/local`, então as raízes saem de `sys.base_prefix` (achado da Task 3); o teste de integração prova que pacotes do `~/.local` e do `PYTHONPATH` ficam invisíveis |
| 2026-10-21 | Fase 4d.1: o proxy carrega `libpython3.14.so.1.0` com `RTLD_GLOBAL` (os módulos de extensão do Fedora não se ligam ao `libpython`) e acha a pasta do plugin por `dladdr`; um Python que não carrega `mobase`/PyQt6 mostra "Python could not be loaded" com `sudo dnf install python3 python3-pyqt6` no painel de diagnóstico |
| 2026-10-21 | Fase 4d.1 (revisão final): no Linux o proxy não se liga ao runner; abre o `libpython` (`RTLD_GLOBAL`) e `plugin_python/dlls/librunner.so` (`RTLD_LOCAL`) por `dlopen` e cria o runner pela fábrica `extern "C"` `mo2_create_python_runner`, sem nunca fechar os handles (o interpretador não pode ser finalizado); qualquer falha é o aviso `DLL_NOT_FOUND` do painel. O Windows continua com o `/DELAYLOAD` |
| 2026-10-21 | Fase 4d.1: o pybind11 3 exigiu uma correção do caster de holder em `shared_cpp_owner.h`; o teste `test_filepath_wrappers` do upstream roda no Linux, com a versão de produto vazia esperada |
| 2026-10-21 | Fase 4d.1, patches dos plugins: o `fnistool` passa `RedirectFiles` como `Z:\…`; o `installer_wizard` abre o script com o desktop e usa caminhos nativos no wizard; o `script_extender_plugin_checker` converte os caminhos Windows dos plugins lidos no log (casando `/home` e `/var/home`, sem diferenciar maiúsculas); o `tool_configurator` acha os INIs sem diferenciar maiúsculas; o `cmake_common` cria o arquivo de sucesso do pip com `cmake -E touch` |
| 2026-10-21 | Fase 4d.2, escopo (decisão do usuário): base Steam/Proton para todos os jogos do `basic_games`, validada em NieR:Automata, Cyberpunk 2077 e Baldur's Gate 3; Stellar Blade fora (sem plugin) |
| 2026-10-21 | Fase 4d.2, abordagem A (decisão do usuário): o `steam::findApp()` do `uibase` é exposto como `mobase.utils.steamApp` (só no Linux), o `find_games()` da Steam é preguiçoso (consulta por app ID, não lista) e `%USERPROFILE%`/`%DOCUMENTS%` apontam para o prefixo do Proton do app ID do jogo (fallback XDG com aviso, uma vez por jogo) |
| 2026-10-21 | Fase 4d.2, spike do LSLib (Task 1) e adiamento (decisão do usuário): o `dotnet Divine.dll` falha no Linux (`TryToValidatePath` usa `System.Uri`, e um caminho Unix vira URI relativa: código 134 em toda ação), então a ordem de carga do BG3 fica para depois; no Linux o plugin do BG3 não baixa nem roda o LSLib e avisa o usuário uma vez por sessão; sem pacote novo (`dotnet-runtime-8.0` dispensável) |
| 2026-10-21 | Fase 4d.2: as compilações usam um `TMPDIR` por worktree (`TMPDIR=/tmp/mo2t`); execuções de smoke simultâneas com o mesmo `TMPDIR` colidiam na memória compartilhada da instância única do Qt (o antigo "erro de SHM") |
| 2026-10-24 | Fase 4e, escopo e abordagem A (decisão do usuário): o `bsapacker` do upstream por `git subtree`, com patches Linux nossos em `deps/bsapacker` (o port do Kaedras serve de referência, não de fonte: o wrapper dele nunca adiciona os arquivos ao `Bsa`, usa um ponteiro nulo no DDS e o `libbsarchpp` 1.0.7 tem o construtor de criação de 4 argumentos quebrado); `libbsarchpp` 1.0.7 estático dentro do plugin; todos os formatos do `bsapacker`, validados só no Skyrim SE; o Windows continua no `libbsarch`. Spec §1 |
| 2026-10-24 | Fase 4e: nenhuma issue aberta no upstream (`Kaedras/*`, `ModOrganizer2/*`) pelos defeitos achados, decisão do usuário |
| 2026-10-24 | Fase 4e: cabeçalhos de compatibilidade do `libbsarch` só no Linux (`deps/bsapacker/linux/include`), em vez de trocar os tipos nos ~30 fontes do upstream: o código Windows não muda e os patches nos fontes ficam em dois pontos (DirectXTex em `#ifdef _WIN32` e o CMake). Spec §3.1 |
| 2026-10-24 | Fase 4e, revisão da Task 2: o `bs_archive_auto` do Linux só apaga o destino se ele não existia antes ou se o `libbsarchpp` já o tinha aberto (truncado); sem nada a empacotar lança antes de tocar em qualquer arquivo e registra só em nível de depuração, para não gerar aviso em cada pacote de Fallout 4/Starfield sem texturas |
| 2026-10-24 | Fase 4e, Task 2: dois consertos de teste valem em toda plataforma e entram como `deps/bsapacker: tests:` (o `MockOrganizer` do upstream não compilava contra o `deps/uibase`; o teste do New Vegas falha no upstream em qualquer plataforma porque o diálogo falso não dá nome ao arquivo); nenhum teste foi excluído |
| 2026-10-24 | Fase 4e, revisão final: num `.bsa` (TES3 a SSE) o `bs_archive_auto` grava os nomes em minúsculas e adiciona cada arquivo com o `Bsa::addFile(caminho, Buffer)` sob o mesmo nome (lê os bytes ele mesmo), deixa de fora com aviso os arquivos sem extensão e, de nomes que só diferem na caixa, mantém o primeiro; os `.ba2` seguem com os caminhos como estão (os testes com extensões em maiúsculas passam neles). A lista negra que não funciona com o valor padrão é só documentada (o código do upstream não muda) |
| 2026-10-24 | Fase 4e, Task 3: o `bs_archive_auto` usa o nível 6 do zlib nos tipos TES4, FO3, FO4, FO4dds e SF, porque o padrão 0 do `libbsarchpp` 1.0.7 grava blocos sem compressão marcados como comprimidos |
| 2026-10-24 | Fases 4b a 4e: merge no `main` com o que os testes manuais de 2026-10-24 acharam registrado como pendência para depois da Fase 5 (decisão do usuário), inclusive o item 3 da 4c.2 (helper travado), que falhou, e o Baldur's Gate 3, adiado. A queda ao reiniciar o MO2 duas vezes no mesmo processo foi diagnosticada (o QtWebEngine apaga o contexto OpenGL de reserva a cada `aboutToQuit`). Os PRs empilhados entram no `main` em avanço rápido; o `fase-4e-bsa` recebeu o `fase-4d2-basic-games` por merge (o rebase não preserva os merges do `git subtree`) |
| 2026-10-27 | Plugins Python de Windows (pedido do usuário: "nossa aplicação deve ser totalmente compatível com todos os plugins do Windows"; caso de teste: RootBuilder). `pluginDataPath()` no Linux passa a ser `~/.local/share/ModOrganizer/plugins/data` (gravável; antes ficava dentro da AppImage, somente leitura). Os plugins de fora do app recebem a camada `mo2_windows_compat`: caminhos sem diferenciar maiúsculas (como o Wine), `\` como separador e `os.chmod` com o significado do Windows; os flags `O_*` do Windows valem 0 no processo todo. A regra das maiúsculas vale só para os plugins da pasta do usuário (decisão do usuário). Código nativo do Windows fica fora. Spec: `docs/superpowers/specs/2026-10-27-windows-plugin-compat-design.md` |

## Pendências por fase

**Fase 2 — encontradas no teste manual (2026-10-17), adiadas a pedido**
1. ~~Sem tela (`WAYLAND_DISPLAY`/`DISPLAY` vazios, ex. por SSH) o MO2 aborta com "has crashed" e backtrace; deveria dizer claramente que não há display e sair.~~ Resolvido na Fase 4c.2 (Task 4: mensagem e código de saída 1 antes da `QApplication`).
2. ~~Konsole como programa de teste precisa de `--separate --nofork`: sem `--separate` ele entrega a janela ao Konsole do host (D-Bus), sai na hora e o VFS desmonta. Corrigir o checklist e o exemplo de executável.~~ Resolvido na Fase 4c.2 (Task 6: checklist da Fase 2 com `--separate --nofork`).
3. ~~Checklist: rodar o MO2 por SSH exige `WAYLAND_DISPLAY`, `XDG_SESSION_TYPE`, `XDG_RUNTIME_DIR`, `DISPLAY` e `XAUTHORITY` (sem `XAUTHORITY` programas X11 como o xterm não abrem: "Authorization required"); ou rodar do Konsole da área de trabalho.~~ Resolvido na Fase 4c.2 (Task 6: nota no checklist da Fase 2 e no README).
4. ~~Checklist item 6b: pela distrobox com `| tee`, Ctrl+C/fechar o terminal derruba só o cliente do podman — o MO2 continua aberto (o mount também continua, como esperado). Ajustar o texto.~~ Resolvido na Fase 4c.2 (Task 6: texto do item ajustado no checklist da Fase 2).
5. ~~Checklist item 8: o MO2 cria `logs/crash.log` vazio ao iniciar; checar "não vazio".~~ Resolvido na Fase 4c.2 (Task 6: checklist da Fase 2 pede `crash.log` não vazio).
6. ~~`mo2-vfs`: aviso `cannot write to stdout (Broken pipe)` quando o MO2 já fechou — silenciar nesse caso.~~ Resolvido na Fase 3 (Task 1, `EPIPE` sem aviso).
7. ~~Da revisão final (adiado junto, decisão de 2026-10-17): helper travado com grupo observado → `helperLost()` chama `deactivated()` com a raiz ainda montada, e o refresh adiado pode varrer um mount vivo ou travado (só quando `update`/`watch` expira durante uma execução; correção sugerida: `keepLeftMounted()` + `m_cleanupNeeded`).~~ Resolvido na Fase 4c.2 (Task 3: o helper travado com programa observado mantém a raiz como montada e só é morto quando o mount some).

Itens menores encontrados nas revisões e adiados (listas completas nos ledgers de cada fase). As pendências da Fase 1 marcadas para a Fase 2 (teste de `fileMapping()`, varredura de pastas, FILETIME/INI, guard de saves, smoke test) foram resolvidas.

**Próximo checkpoint**
- Compilar no Windows as dependências com os nossos patches (`deps/`); hoje o CI Windows usa as dependências do upstream e nossos patches só foram conferidos por análise (`unifdef`).

**Fase 3 (Steam/Proton) — resolvidas na Fase 3 (spec §9)**
- ~~**Distrobox:** rodar o `mo2-vfs` no host ou antecipar o AppImage~~ (ponte `distrobox-host-exec`, Task 7).
- ~~Processos do Wine/Proton que saem do grupo observado (`setsid`/`wineserver`)~~ (espera do `wineserver` pelo `cwd`, Task 2; SKSE real confirmado na Task 3, 2026-10-18). ~~Identificar processos do Wine/Proton por `/proc/<pid>/cmdline`~~ (substituído pelo `cwd` do `wineserver`).
- ~~`waitForAllUSVFSProcessesWithLock` devolve `Completed` com mount ativo; segundo "Executar" faz `update` duplo; diretório de trabalho vazio usa o cwd do MO2~~ (Tasks 8, 9 e 11).
- ~~Zumbis não reapados~~ (o `mo2-vfs` reapa os filhos que inicia).
- ~~Espera de processos: `UntouchedCommandLineArguments` ainda usa aspas no estilo Windows~~ (argumentos do executável divididos como a linha de comando do Windows, Task 9).
- Novo e resolvido por construção: `/home` × `/var/home` dentro do container são mounts separados; como VFS e programas rodam no host, não há dois caminhos para o mesmo mount.

**Fase 3 (sobras — ficaram para depois)**
- Cache de diretórios do Wine após `update` a quente (não testado; a interface fica travada durante a execução).
- `waitInactive` espera até 5 s após o Unlock; o destrutor do conector pode bloquear a GUI até 5 s com grupo vivo.
- ~~Aviso de VFS perdido só aparece no `afterRun` (execuções que o pulam avisam no próximo Run).~~ Corrigido em 2026-12-26 (branch `fix-unlock-wait`): também avisa depois de um "Unlock" e nas execuções sem refresh.
- ~~Estado "não foi possível desmontar" nunca reconfere o mountinfo (refresh fica adiado até o próximo Run)~~ (resolvido na Fase 4c.2, Task 2: a cada 5 s); ~~`reportError()` do `uibase` Linux abre modal mesmo offscreen (`run` pela linha de comando não termina após erro)~~ (corrigido em 2026-12-26, branch `fix-run-error-dialog`; com tela, o diálogo continua); no Windows, `run` sem UI perde o motivo no diálogo (mudança do `beforeRun` sem `#ifndef _WIN32`).
- ~~Passthrough (desligado por padrão): `O_RDWR` reaberto sem necessidade, janela create-vs-open, `ETXTBSY` espúrio após release tardio~~ Corrigidos em 2026-12-26 (branch `fix-vfs-passthrough`); a contabilidade ficou em `mo2-vfs/src/io_modes.rs`, testada sem privilégio. "Contagem de `io_modes` vaza em open interrompido" não era defeito (teste `killed_during_open_is_released`). Falta exercitar com o passthrough real (`CAP_SYS_ADMIN`).
- Whiteouts: ~~o caminho antigo de um rename continua mascarado até desmontar (esconde mod instalado depois)~~ (corrigido em 2026-12-26, branch `fix-rename-whiteout`: a máscara vale para as camadas montadas quando o nome foi escondido; um arquivo novo numa delas continua escondido até desmontar); ~~whiteouts por origem superdisfarçam quando uma fonte tem dois destinos~~ (corrigido em 2026-12-26, branch `fix-whiteout-two-destinations`; um arquivo renomeado também fica por cima de todas as camadas acima dele); nunca são coletados. ~~Criar um arquivo com um nome que um rename escondeu dá `EEXIST` se o Overwrite ainda tem esse arquivo no disco~~ (corrigido em 2026-12-27, branch `fix-create-hidden-file`: o arquivo escondido é removido antes; um arquivo escrito por fora continua dando `EEXIST`).
- `AsyncPipe` (fds) na espera de processos.
- O helper e o `--cleanup` só desmontam mounts do próprio processo (2026-12-26, branch `fix-mount-ownership`): a origem do mount é `mo2-vfs-<pid>-<start time>`, gravada em `state-<pid>.json`. Como root a origem é só `mo2-vfs`, sem essa proteção. O fuser 0.18 desmontava o caminho de novo no `Drop`, e o `join_within` evitava isso; o fuser 0.20 não faz isso se a conexão já acabou, e o contorno saiu em 2026-12-27.
- ~~Extração temporária de FOMOD/readme em `/tmp` compartilhado: usar `QTemporaryDir` por processo e rejeitar `..` nos caminhos do arquivo compactado.~~ Feito em 2026-11-21 (branch `fix-release-2526`): o `archive` recusa entradas com caminho fora do destino (absolutos, `..`), pulando-as com aviso; no Linux, o processo primário cria uma pasta privada `mo2-XXXXXX` (0700, `owner.pid`) no `TMPDIR` e o `InstallationManager` extrai nela os arquivos para os instaladores (`extractFile(s)`, `createFile`); o `installer_fomod` relê do mesmo lugar (a raiz sai dos caminhos que o `extractFiles` devolve). O `TMPDIR` do processo não muda (abordagem B da spec §5.2), então os plugins Python e os programas abertos pelo MO2 seguem no `/tmp` (decisão do usuário). A pasta some na saída normal (só pelo processo dono); depois de uma queda, a próxima abertura apaga as pastas `mo2-*` do usuário com dono morto. O LOOT continua usando `QDir::tempPath()`.
- ~~Curingas (`*`, `?`) em `shellDelete` só quando o caminho literal não existir.~~ Corrigido em 2026-12-26 (branch `fix-shell-wildcards`; vale também para copiar e mover): excluir um mod chamado `Mod *` apagava `Mod A`. Na mesma branch: mover o conteúdo do Overwrite para um mod, nos jogos com uma só pasta de dados (Skyrim SE), não movia nada e dizia "Move successful." (o caminho terminava em `\*`).
- Remover os encaminhadores de include obsoletos do `uibase` (mais de 20 arquivos usam). Decisão de 2026-12-27: ficam, porque os includes são de plugins importados do upstream por `git subtree`, e trocá-los criaria conflitos a cada sincronização.
- Flake conhecido do CI: uma queda do app (core dump) no passo de seleção de instância do smoke test, vista 1 vez e não reproduzida em 60 execuções; acompanhar. ~~`--no-sandbox` do smoke deveria valer só como root~~ (feito em 2026-12-27, branch `chore-maintenance`).
- Novas, da revisão por tarefa da Fase 3 (a revisão final do branch pode corrigir algumas):
  - ~~`uibase`: o formatador de log de `QVariant` segfaulta com um `QVariant` inválido (`typeName()` nulo); contornado gravando `QString()` em vez de inválido em `environment`.~~ Corrigido em 2026-12-26 (branch `fix-run-stops-waiting`, teste `FormatterTest.InvalidQVariant`).
  - ~~`waitForAllUSVFSProcessesWithLock` pode girar sem pausa se um pid listado não aparecer em `/proc` (zumbi antes de ser reapado).~~ Corrigido em 2026-12-26 (branch `fix-wait-spin`): espera o primeiro programa da lista que ainda roda e, sem nenhum, pergunta de novo a cada 100 ms.
- ~~`mo2-vfs`, raiz só com mappings de arquivo (2026-10-18): `unlink plugins.txt` seguido de `create plugins.txt` apaga o arquivo do perfil e cria o novo na pasta real (o USVFS redirecionaria para o mapping); mesma classe do rename sobre mapping de arquivo (que já dá `EXDEV`).~~ **Corrigido em 2026-12-26 (branch `fix-vfs-file-mapping-recreate`):** recriar o arquivo apagado grava no arquivo mapeado, e renomear um temporário para o lugar dele dá `EXDEV` mesmo depois do `unlink` (quem aceita cópia grava no mapeado). Sobra: se um `update` a quente chegar entre o `unlink` e o `create`, a origem não existe, a camada é ignorada e o arquivo novo vai para a pasta real.

**Fase 4 (Ecossistema)**
- Desenho `read64`/`readWinLong` + `static_assert` para substituir o guard de CI dos saves (o guard não vê `read(v)` deduzido nem grafias raras).
- ~~`MO2_VFS_TIMEOUT_MS` também pode alongar o timeout: limitar a 30 s~~ (resolvido na Fase 4c.2, Task 1); `mo2-vfs`: ~~stdin não-UTF-8 tratado como EOF~~ (resolvido em 2026-12-26: a linha vira um erro `bad_request`), ~~`println!` do modo de limpeza entra em pânico com EPIPE~~ (resolvido na Fase 3), ~~validar destino "/" em mapeamento de arquivo (hoje `expect()`)~~ (resolvido em 2026-12-26: erro `bad_mapping`, também para pastas), mapeamento de arquivo ignora sufixos de skip.
- ~~`plugin_python`: `cmake_common` exige Python 3.13 exato; ramo `pylupdate6.exe`.~~ Resolvido na Fase 4d.1 (Task 1: no Linux a versão vem do Python do sistema e `pyuic6`/`pylupdate6` vêm do `PATH`).
- ~~Credenciais via keyring~~ (Fase 4a); ~~mensagem amigável quando o MO2 foi aberto como root antes (`/tmp/qipc_*`)~~ (feito em 2026-12-26, branch `fix-startup-messages`: a mensagem lista os arquivos e os donos; o MO2 não os apaga).
- ~~Lixeira por ponto de montagem (`.Trash-$uid`).~~ Feito em 2026-12-26 (branch `fix-trash-other-disks`, teste `ShellDelete.RecycleOnAnotherFileSystem`): num disco diferente do `~/.local/share` a exclusão falhava; o `.Trash` compartilhado, criado pelo administrador, não é usado.
- ~~Escrita de INI atômica~~ (feito em 2026-12-26, branch `fix-ini-atomic-write`: temporário + `rename`, com gravação direta quando o arquivo não pode ser trocado: hard links, outro dono, pasta sem escrita; teste `Registry.FailedWriteKeepsTheFile`); ~~respeitar a codificação do arquivo na escrita; leitor de INI tratando seções repetidas como o Windows~~ (feito em 2026-12-26, branch `fix-ini-encoding`: UTF-16 LE com BOM, UTF-8 com ou sem BOM ou Windows-1252; o texto que a codificação não representa é recusado com `EILSEQ`, sem alterar o arquivo; só vale a primeira seção de cada nome). ~~Texto não ASCII em arquivo só ASCII ou novo sai em UTF-8 (no Windows seria ANSI)~~ (feito em 2026-12-27, branch `fix-ini-new-files`: sai em Windows-1252, ou em UTF-8 se a codificação não o representa ou se os bytes seriam lidos como UTF-8; teste `Registry.NewTextIsAnsi`). O `#` não é comentário, como no Windows.
- Texto do aviso da Fase 3 em inglês no código-fonte (traduções).
- ~~Bugs do `bsatk`~~ **Corrigidos (2026-12-27, branch `fix-python-plugin-compat`):** `extract()` gravava os bytes seguintes do BSA depois de um arquivo sem compressão; `writeData` invertido; `%s` com path; e um arquivo danificado dentro do BSA travava a extração ou encerrava o MO2 (exceção numa thread), agora só ele é pulado. Reportar ao upstream continua em aberto.

**Fase 4c.3 (Ferramentas pelo VFS)**
- O comando `run` às vezes para de esperar o programa antes de ele terminar: visto duas vezes com o log em nível normal no spike de 2026-10-21, nunca em debug. O MO2 sai com "mo2-vfs is still running, left to end by itself" e o mount fica até o programa sair. **Uma causa corrigida em 2026-12-26 (branch `fix-run-stops-waiting`):** o `/proc/<pid>/stat` mostra o estado da thread principal, então um processo cuja thread principal terminou, com outras ainda vivas, aparece como `Z`, e a espera o dava por encerrado; agora só conta como encerrado se não restam outras threads (teste `EnvModule.ProcessWithoutItsMainThreadIsRunning`). Não se sabe se foi o que aconteceu no spike: as duas execuções não foram reproduzidas.

**Fase 4d.2 (`basic_games`)**
- Reativar a ordem de carga do Baldur's Gate 3 (`dotnet Divine.dll`, gerando o `modsettings.lsx`) quando o LSLib aceitar caminhos Unix (hoje `System.Uri` os trata como relativos). Não basta remover o desvio do Linux em `LSLibRetriever.download_lslib_if_missing()`: também é preciso levar o `pak_parser` ao `Divine.dll` (`_divine_command` aponta para o `Divine.exe`, `pak_parser.py:41`; `run_divine` usa `subprocess.CREATE_NO_WINDOW`, que só existe no Windows, `pak_parser.py:207`, e deve rodar `dotnet Divine.dll`), trocar o nome do asset baixado do GitHub e retirar o desvio das ferramentas "Check For LsLib Updates" e "Reparse Pak Metadata".
- ~~Mapear para o prefixo os jogos que leem `LOCALAPPDATA`/`%APPDATA%` do ambiente (`game_thug2`, `game_msfs2020`, `game_subnautica`) e a pasta de usuário do `game_oblivion_remaster.py`~~ (feito em 2026-12-27, branch `fix-games-linux`: variáveis `%APPDATA%` e `%LOCALAPPDATA%` em `replace_variables()`; os caminhos com `\` das propriedades dos jogos viram `/` no Linux, o que também conserta a pasta de dados do Oblivion Remastered e os Dragon Age).

**Fase 5 (Distribuição)**
- ~~Nota de proveniência/licença do `dxgiformat.h`~~ Resolvido na Fase 5 (Task 5): `build/appimage/licenses/THIRD-PARTY-NOTICES.md` registra a proveniência (pelo cabeçalho do arquivo e pelo histórico; não foi possível provar de forma independente que não deriva do mingw-w64/Wine).
- ~~`7z.so` com libstdc++ dinâmica~~ Resolvido na Fase 5 (Task 5): o AppImage leva a libstdc++ e a libgcc_s (o `AppRun` usa a do host se for mais nova), e `scripts/check-appdir.sh` falha se um ELF do AppDir, o `7z.so` inclusive, resolve a libstdc++ fora dele.
- ~~Separar símbolos de depuração (binário de ~345 MB)~~ Resolvido na Fase 5 (Task 5): `build-appimage.sh` separa os símbolos em `ModOrganizer-<versão>-x86_64.debug.tar.zst` (`.build-id`); uso em `docs/user/*/troubleshooting.md`.
- ~~Cache da imagem do container no CI~~ Resolvido na Fase 5 (Task 9): `.github/actions/build-image`, usado por `linux.yml` e `release-linux.yml`.
- ~~Avisos do Node 20 nas actions~~ Resolvido na Fase 5 (Task 9): `actions/checkout@v7`, `cache@v6`, `upload-artifact@v7` nos workflows.

- ~~Corrupção de heap intermitente na varredura de pastas (`malloc(): corrupted top size` no e2e do VFS, CI da v2.5.2.2, 2026-10-25)~~ **Corrigido em 2026-12-26 (branch `investigate-refresher-heap`):** as threads da varredura (`archiveParsing()`) e da verificação de problemas (`isEnabled()` dos plugins) liam o mesmo `QSettings` que a interface usa. O `QSettings` não é seguro entre threads: ele monta a chave com o prefixo do grupo, que a interface troca em `beginGroup()` e nos arrays (`customExecutables` ao iniciar), e a cópia passa do fim do buffer. Agora os utilitários de `settingsutilities.h` usam uma trava recursiva (teste `SettingsUtilities.ReadersInOtherThreadsWhileGroupsAreOpen`). O defeito existe no upstream. A queda original do CI não foi reproduzida no aplicativo; a mesma mensagem foi reproduzida num programa isolado.

**Testes manuais de 2026-10-24 (4b a 4e) — para corrigir depois da Fase 5 (decisão do usuário)**
1. ~~**MO2 cai ao se reiniciar pela segunda vez no mesmo processo**~~ **Corrigido na Fase 5 (Task 1): `Qt::AA_ShareOpenGLContexts` em `main.cpp`; o smoke test reinicia uma vez no mesmo processo (`MO2_SMOKE_RESTART_ONCE`). Falta a confirmação manual ([checklist](docs/testing/phase5-manual-checklist.md), seções 1 e 3, passo 7).** Diagnóstico original: **MO2 cai ao se reiniciar pela segunda vez no mesmo processo** (SIGSEGV; cinco core dumps em 2026-10-24, nos builds da 4d.2 e da 4e). O gatilho é trocar de jogo (**Change Game**), abrir uma instância pelo gerenciador ou criar uma instância, e depois reiniciar ou fechar de novo. No Linux o MO2 reinicia no laço do `main.cpp` com o mesmo `QApplication`, e cada `ExitModOrganizer()` chama `qApp->exit()`, que no Qt 6.11 emite `aboutToQuit`. O QtWebEngine (`OzoneUtilQt::getQOpenGLContext()`, `src/core/ozone/ozone_util_qt.cpp`), quando não há contexto global compartilhado, cria uma única vez um `QOpenGLContext` de reserva estático e liga `delete tmpGLContext` ao `aboutToQuit`. No segundo `aboutToQuit` o contexto é apagado de novo (*double free*): a pilha é `CreateInstanceDialog::finish` ou `InstanceManagerDialog::openSelectedInstance` → `ExitModOrganizer` → `QCoreApplication::exit` → `aboutToQuit` → o lambda do QtWebEngine. O caminho é só do Linux (Ozone), por isso o upstream no Windows não cai. O MO2 não liga `Qt::AA_ShareOpenGLContexts`. Correções a avaliar: ligar `Qt::AA_ShareOpenGLContexts` antes de criar o `QApplication` (com o contexto global, o QtWebEngine não cria o de reserva), ou reiniciar com um novo processo (`execv`) no Linux. A queda de 18:40, com o `gdb` conectado, é esta mesma.
2. ~~**Queda em `MOBase::TutorialControl::lockUI`**~~ **Protegida em 2026-11-21 (branch `fix-release-2526`, com o OK do usuário):** `lockUI`, `simulateClick` e `waitForTabOpen` não fazem nada quando a `QQuickWidget` (ou o `rootObject()` dela) já é nula (teste `uibase-tutorial-tests`, `TutorialControlTest.*AfterFinishDoesNotCrash`, offscreen). Diagnóstico: core dump de 2026-10-24 19:03 (build da 4d.2, chamada pelo QML). Um programa de teste com o `libuibase` e o QML/JS reais mostrou que a pilha aparece quando o script chama `lockUI` entre `finish()` (que zera `m_TutorialView`, `tutorialcontrol.cpp`) e o `deleteLater` da view (via `tutorials.js:59`, `nextStep`); depois da deleção o Qt solta as ligações do JS. O caminho real que roda JS nessa janela não foi achado (candidatos: `organizer.modInstalled.connect(nextStep)` e `applicationWindow.modInfoDisplayed.connect(nextStep)`, `tutorial_firststeps_main.js:102` e `:157`, este nunca desligado). O defeito existe no upstream (mesmo código): a proteção pode ser proposta a ele. Roteiro manual: [checklist da v2.5.2.5](docs/testing/release-2526-manual-checklist.md), seção 2.
3. **4c.2, item 3 (helper travado) falhou:** com o `mo2-vfs` parado (`pkill -STOP`), depois de **Unlock** e **Run**, a thread principal do MO2 trava para sempre num `statx` (FUSE `request_wait_answer`) de `<My Games>/Skyrim Special Edition/__MO_Saves`, antes da espera de 30 s do `update`. Com o helper normal, um catchpoint do `gdb` nesse `statx` não dispara no mesmo caminho (SKSE → Unlock → Run), então a chamada vem de um caminho só tomado com o helper travado; ainda não capturada. Direção: o MO2 não deve tocar caminhos dentro do mount pela thread da interface enquanto o VFS está ativo. **Corrigido em 2026-12-26 no **Run** (branch `fix-stuck-helper-hang`), falta repetir o teste manual:** pelo código, a chamada é a do `prepareProfile()` (`GamebryoLocalSavegames`, `saves.exists()`), que o `tool_inibakery` chama no `onAboutToRun`, antes do `update`; não se explica por que o catchpoint não a viu com o helper normal. O `beforeRun()` agora pergunta antes ao helper se ele responde (`VfsConnector::checkResponsive()`, até 10 s) e recusa o Run com uma mensagem (teste `VfsConnectorTest.CheckResponsiveFindsAStoppedHelper`). Outras telas que leem pastas do mount ainda podem travar com o helper parado.
4. **Baldur's Gate 3 (4d.2, adiado):** a versão nativa do Linux (`bin/bg3`, ELF), que a Steam instala quando não há Proton forçado, não é reconhecida pelo plugin (procura `bin/bg3.exe`); suportá-la é trabalho novo (pastas de mods e saves fora do prefixo; o Script Extender só existe para Windows). Com o Proton, o jogo abre pelo MO2, mas um save cujo nome tem acento ("Câmara Isolada") falhou ("Failed to create dir: …\Savegames\Story\…, File not found."); falta comparar com o jogo aberto pela Steam, sem o MO2. A ordem de carga (`modsettings.lsx`) continua sem o LSLib.
5. **Foco do jogo no KDE Wayland:** o jogo iniciado pelo MO2 (janela X11 pelo XWayland, sem `_NET_STARTUP_ID`) não recebe o foco; o KWin o marca como "pede atenção" e o teclado fica com a janela anterior. Contorno: regra de janela do KWin para `steam_app_.*` sem prevenção de roubo de foco. Correção a avaliar no MO2: passar um token de ativação XDG ao programa (não verificado que o Wine o use).
6. ~~**Log do `mo2-vfs` cheio de `ioctl … Not Implemented`**~~ **Corrigido em 2026-11-21 (branch `fix-release-2526`): `Filesystem::ioctl` responde `ENOTTY` sem aviso (`mo2-vfs/tests/fs_ioctl.rs`).** Diagnóstico original: mais de 8 mil linhas numa sessão curta do BG3 (`FS_IOC_GETFLAGS` e `VFAT_IOCTL_READDIR_BOTH` do Wine).
7. **Pandora (janela com duas barras de título e o mouse deslocado) e prévia preta do BodySlide:** não diagnosticados. Tela 4K com escala 2,7 no KDE e Wine a 96 DPI; testar fora do MO2 para separar Wine de MO2.
8. ~~**NieR:Automata** sem `ModDataChecker`~~ **Corrigido (2026-12-27, branch `fix-games-linux`):** `data/` e DLLs ao lado do jogo são aceitos; `pl/`, `wp/` etc. e arquivos soltos como `pl0000.dat` vão para `data/`.
9. ~~**Registro `nxm://`/`.mo2list` tomado por outro AppImage**~~ **Corrigido em 2026-11-21 (branch `fix-release-2526`):** visto na máquina do autor (o `nxm` apontava para `~/Downloads/…2.5.2.2`, o `.mo2list` para um worktree apagado). Os dois `.desktop` têm `X-ModOrganizer-Version`; sem `force`, o nosso `.desktop` só é regravado se falta, se o programa do `Exec` não existe mais ou se a versão gravada falta, não se lê ou é menor que a em execução. Confirmação manual: [checklist da v2.5.2.5](docs/testing/release-2526-manual-checklist.md), seção 1.
