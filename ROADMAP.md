# Roadmap — Mod Organizer 2 nativo no Linux

Objetivo: MO2 nativo no Linux, com todas as funcionalidades da versão Windows, gerenciando mods de jogos da Steam executados via Proton. Plataforma de referência: Bazzite.

- Design completo: [`docs/superpowers/specs/2026-10-14-mo2-linux-port-design.md`](docs/superpowers/specs/2026-10-14-mo2-linux-port-design.md)
- Estado atual e pendências: [`STATE.md`](STATE.md)

Cada fase passa por: especificação → plano → implementação com revisão por tarefa → revisão final → checkpoint de CI (Linux + Windows) → teste manual no Bazzite.

## Visão geral

| Fase | Nome | Entrega | Pronto quando | Status |
|---|---|---|---|---|
| 1 | Build nativo | MO2 compila e abre no Linux; plugins Bethesda + instaladores; sem VFS | Gerencia instâncias, perfis e mods no Bazzite; build Windows continua passando | ✅ Concluída (2026-10-15) |
| 2 | VFS FUSE | Processo auxiliar Rust `mo2-vfs` + integração no `VfsConnector` | Testes de integração passando; "Executar" de um programa Linux nativo mostra a visão virtual montada | ✅ Concluída (2026-10-17) |
| 3 | Steam/Proton | Descoberta de jogos e prefixos; execução de `.exe` via Proton com VFS montado | Skyrim SE + SKSE rodando com mods | ✅ Concluída (2026-10-18) |
| 4a | Nexus + `nxm://` + keyring | Login do Nexus lembrado (Secret Service); MO2 registra-se como handler de `nxm://`; downloads pelo site do Nexus | Baixar e instalar mod do Nexus por `nxm://`, inclusive FOMOD (critério 3) | ✅ Concluída (2026-10-18) |
| 4b | LOOT | `lootcli` nativo com libloot, masterlist, `plugins.txt` no prefixo | Ordenação com LOOT (critério 4) | ✅ Concluída (2026-10-24) |
| 4c.1 | Plugins C++ restantes | installer_bain, installer_bundle, preview_base, preview_bsa, bsa_extractor, diagnose_basic, check_fnis, tool_inieditor, tool_inibakery | Todas as funcionalidades | ✅ Concluída (2026-10-24) |
| 4c.2 | Pendências da Fase 2 | as 6 pendências adiadas do teste manual e da revisão final da Fase 2 | — | ✅ Concluída (2026-10-24; o item 3 do teste manual, helper travado, falhou e ficou para depois da Fase 5) |
| 4c.3 | Ferramentas pelo VFS | BodySlide, Nemesis/Pandora, xEdit de outros jogos | Ferramentas pelo VFS (critério 6) | ✅ Concluída (2026-10-24) |
| 4d.1 | Plugins Python — runtime | `plugin_python` (pybind11 + Python 3.14 + PyQt6 do Fedora) + seis plugins (preview_dds, form43_checker, script_extender_plugin_checker, tool_configurator, installer_wizard, fnistool) | Todas as funcionalidades | ✅ Concluída (2026-10-24) |
| 4d.2 | `basic_games` | Suporte a jogos da comunidade (`basic_games`) sobre o runtime da 4d.1 | Todas as funcionalidades | ✅ Concluída (2026-10-24) |
| 4e | BSA/BA2 | Criação de BSA/BA2 nativa | Todas as funcionalidades | ✅ Concluída (2026-10-24) |
| 5 | Distribuição | AppImage, CI de release, documentação de usuário | Instalação em um clique no Bazzite | 🟡 Em andamento (implementação feita; falta o repositório público e o teste manual) |

## Fase 1 — Build nativo

Plano: [`docs/superpowers/plans/2026-10-14-phase1-native-build.md`](docs/superpowers/plans/2026-10-14-phase1-native-build.md) · Checklist manual: [`docs/testing/phase1-manual-checklist.md`](docs/testing/phase1-manual-checklist.md)

- Superprojeto com dependências do upstream em `deps/` (`git subtree`, acompanhando o `master`), container Fedora 44, `build.sh`, CI Linux e CI Windows (sob demanda, `[windows-ci]`).
- Bibliotecas portadas: `cmake_common`, 7-Zip 26.01, `archive`, `uibase`, `bsatk`, `esptk`, `lootcli` (header), `dds-header`.
- App: camada `env` Linux (`src/linux/`), árvore de dados nativa, `VfsConnector` (nulo no Linux), execução desativada com aviso, smoke test até a seleção de instância.
- Plugins: `game_bethesda` (16 jogos), `installer_quick`, `installer_manual`, `installer_fomod`.
- Linha de base de desempenho: refresh de 2.000 mods ≈ 1,6 s (cache quente); abertura até a janela principal ≈ 1,2 s.

## Fase 2 — VFS FUSE (`mo2-vfs`, Rust)

Spec: [`docs/superpowers/specs/2026-10-15-phase2-vfs-fuse-design.md`](docs/superpowers/specs/2026-10-15-phase2-vfs-fuse-design.md) · Plano: [`docs/superpowers/plans/2026-10-15-phase2-vfs-fuse.md`](docs/superpowers/plans/2026-10-15-phase2-vfs-fuse.md) · Checklist manual: [`docs/testing/phase2-manual-checklist.md`](docs/testing/phase2-manual-checklist.md) · Benchmarks: [`benchmarks/results/2026-10-phase2-vfs.md`](benchmarks/results/2026-10-phase2-vfs.md)

Substitui o USVFS. O MO2 monta, via FUSE, a visão mesclada dos mods sobre as pastas do jogo enquanto o programa roda.

- Entrada: a `MappingType` já gerada por `OrganizerCore::fileMapping` (extraída e coberta por testes).
- `mo2-vfs` é um **processo auxiliar** (crate `fuser`), iniciado pelo `LinuxVfsConnector`; conversa com o MO2 por JSON em stdin/stdout. Sem Corrosion, `cxx` nem `cbindgen`: o CMake do app não compila Rust (o binário é achado ao lado do executável ou em `MO2_VFS_BINARY`).
- Um mount por destino, com a pasta original como camada de menor prioridade; busca sem diferenciar maiúsculas/minúsculas.
- Arquivos novos vão para `overwrite/`; editar um arquivo de mod altera o arquivo do mod (como o USVFS). **Originais protegidos:** arquivos da pasta do jogo nunca são apagados nem renomeados; excluir só esconde até desmontar e renomear copia para a camada de criação.
- "Executar" funciona para **programas Linux nativos** (demonstração da fase); `.exe` continua com o aviso da Fase 3.
- Ciclo de vida: monta só ao executar e desmonta sozinho quando o último grupo de processos observado termina; limpeza de mounts órfãos ao abrir o MO2 (arquivo de estado + `fusermount3 -u`). O refresh de mods fica adiado enquanto há mount ativo e roda ao desmontar.
- Atualização a quente (`update`) com troca atômica da árvore e invalidação do cache do kernel.
- Testes: árvore em Rust puro, integração montando em diretório temporário, protocolo, testes C++ do conector, execução ponta a ponta de um programa nativo, smoke test até a janela principal.
- Desempenho (2.000 mods, 200 mil arquivos): mount 916 ms, update 906 ms, `readdir` 0,84x do nativo, `open`+`read` 3,36x (meta de 2x não atingida; causa medida, sem passthrough sem privilégio).
- Pendências herdadas da Fase 1 resolvidas; o que sobrou: ver [`STATE.md` → Pendências por fase](STATE.md#pendências-por-fase).

## Fase 3 — Steam/Proton

Spec: [`docs/superpowers/specs/2026-10-17-phase3-steam-proton-design.md`](docs/superpowers/specs/2026-10-17-phase3-steam-proton-design.md) · Plano: [`docs/superpowers/plans/2026-10-17-phase3-steam-proton.md`](docs/superpowers/plans/2026-10-17-phase3-steam-proton.md) · Checklist manual: [`docs/testing/phase3-manual-checklist.md`](docs/testing/phase3-manual-checklist.md)

Inicia jogos e ferramentas Windows com os mods ativos, via Proton.

- Módulo de descoberta da Steam no `uibase` (`steam::`): parser de VDF, `libraryfolders.vdf`, `appmanifest_*.acf`, `config.vdf` (Proton por jogo, pela instalação da Steam dona do jogo), `compatdata/<appid>`, Protons instalados (`steamapps/common` e `compatibilitytools.d`); Steam nativa, Flatpak e bibliotecas em outros discos.
- "My Games", saves e AppData dos plugins de jogo (`game_bethesda`) apontam para dentro do prefixo do Proton; sem prefixo, voltam às pastas XDG.
- **O VFS e os programas rodam no host**, mesmo com a interface do MO2 no distrobox `mo2-run`: o `LinuxVfsConnector` inicia o `mo2-vfs` por `distrobox-host-exec` (`MO2_VFS_BRIDGE=auto|direct|host`). Programas que só existem dentro do container deixam de poder ser executados pelo MO2.
- O `mo2-vfs` inicia o programa (pedido `spawn`, evento `exited`) e o observa; para programas Windows, o `ProtonLauncher` monta `umu-run <exe>` com `WINEPREFIX`, `GAMEID`, `SteamAppId`, `PROTONPATH` etc. `umu-run` é obrigatório (sem fallback para `proton run`).
- Desmontagem: quando todos os grupos de processos terminam **e** o `wineserver` do prefixo (achado pelo `cwd` em `/tmp/.wine-<uid>/server-<dev>-<ino>`) saiu; cobre programas que se relançam, como o `skse64_loader.exe`.
- Proton e variáveis de ambiente configuráveis por executável (grupo "Proton" do diálogo de executáveis); argumentos divididos como a linha de comando do Windows.
- Escopo testado: Steam nativa e Skyrim SE no Bazzite; Flatpak e outros discos com fixtures; ferramenta validada: SSEEdit. xEdit de outros jogos, BodySlide e Nemesis/Pandora ficam para a Fase 4. Jogo e ferramenta ao mesmo tempo no mesmo prefixo não são suportados.
- Resultado dos spikes (2026-10-17, spec §1.2): `umu-run` no host vê o VFS do host; dentro do container o Wine só vê o VFS pelo mesmo caminho do mount (`/home` × `/var/home` são mounts separados lá), por isso VFS e jogo no host; os processos do Proton saem do grupo observado, mas o `umu-run` só sai depois do `wineserver` (`waitforexitandrun`); o `cwd` do `wineserver` identifica o prefixo; `distrobox-host-exec` serve de ponte para o protocolo JSON. O SKSE real foi verificado no ponto de controle da Task 3 (2026-10-18, `mo2-vfs` rodando direto no host): o `skse64_loader.exe` iniciou o `SkyrimSE.exe`, o SKSE carregou pelo `Data` montado e respondeu a `getskseversion`, e o mount caiu 0,09 s depois do `umu-run` sair, com o jogo já fechado; o grupo do `umu-run` cobriu o relançamento do loader, e a espera do `wineserver` ficou como rede de segurança.
- Meta: Skyrim SE + SKSE rodando com mods no Bazzite — **teste manual aprovado em 2026-10-18** (MO2 no box, ponte `distrobox-host-exec`, Skyrim SE + SKSE e SSEEdit); ✅ com o CI verde e o merge no `main` (PR #1, 2026-10-18).
- Pendências herdadas resolvidas e o que sobrou: ver [`STATE.md` → Pendências por fase](STATE.md#pendências-por-fase).

## Fase 4 — Ecossistema

Dividida em subfases (spec da 4a, §1.1).

Fase 4a — Spec: [`docs/superpowers/specs/2026-10-18-phase4a-nexus-nxm-keyring-design.md`](docs/superpowers/specs/2026-10-18-phase4a-nexus-nxm-keyring-design.md) · Plano: [`docs/superpowers/plans/2026-10-18-phase4a-nexus-nxm-keyring.md`](docs/superpowers/plans/2026-10-18-phase4a-nexus-nxm-keyring.md) · Checklist manual: [`docs/testing/phase4a-manual-checklist.md`](docs/testing/phase4a-manual-checklist.md)

Fase 4b — Spec: [`docs/superpowers/specs/2026-10-18-phase4b-loot-design.md`](docs/superpowers/specs/2026-10-18-phase4b-loot-design.md) · Plano: [`docs/superpowers/plans/2026-10-18-phase4b-loot.md`](docs/superpowers/plans/2026-10-18-phase4b-loot.md) · Checklist manual: [`docs/testing/phase4b-manual-checklist.md`](docs/testing/phase4b-manual-checklist.md)

Fase 4c.1 — Spec: [`docs/superpowers/specs/2026-10-20-phase4c1-cpp-plugins-design.md`](docs/superpowers/specs/2026-10-20-phase4c1-cpp-plugins-design.md) · Plano: [`docs/superpowers/plans/2026-10-20-phase4c1-cpp-plugins.md`](docs/superpowers/plans/2026-10-20-phase4c1-cpp-plugins.md) · Checklist manual: [`docs/testing/phase4c1-manual-checklist.md`](docs/testing/phase4c1-manual-checklist.md)

Fase 4c.2 — Spec: [`docs/superpowers/specs/2026-10-20-phase4c2-pendencias-design.md`](docs/superpowers/specs/2026-10-20-phase4c2-pendencias-design.md) · Plano: [`docs/superpowers/plans/2026-10-20-phase4c2-pendencias.md`](docs/superpowers/plans/2026-10-20-phase4c2-pendencias.md) · Checklist manual: [`docs/testing/phase4c2-manual-checklist.md`](docs/testing/phase4c2-manual-checklist.md)

Fase 4c.3 — Spec: [`docs/superpowers/specs/2026-10-21-phase4c3-ferramentas-design.md`](docs/superpowers/specs/2026-10-21-phase4c3-ferramentas-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4c3-ferramentas.md`](docs/superpowers/plans/2026-10-21-phase4c3-ferramentas.md) · Checklist manual: [`docs/testing/phase4c3-manual-checklist.md`](docs/testing/phase4c3-manual-checklist.md)

Fase 4d.1 — Spec: [`docs/superpowers/specs/2026-10-21-phase4d1-python-design.md`](docs/superpowers/specs/2026-10-21-phase4d1-python-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4d1-python.md`](docs/superpowers/plans/2026-10-21-phase4d1-python.md) · Checklist manual: [`docs/testing/phase4d1-manual-checklist.md`](docs/testing/phase4d1-manual-checklist.md)

Fase 4d.2 — Spec: [`docs/superpowers/specs/2026-10-21-phase4d2-basic-games-design.md`](docs/superpowers/specs/2026-10-21-phase4d2-basic-games-design.md) · Plano: [`docs/superpowers/plans/2026-10-21-phase4d2-basic-games.md`](docs/superpowers/plans/2026-10-21-phase4d2-basic-games.md) · Checklist manual: [`docs/testing/phase4d2-manual-checklist.md`](docs/testing/phase4d2-manual-checklist.md)

Fase 4e — Spec: [`docs/superpowers/specs/2026-10-24-phase4e-bsa-design.md`](docs/superpowers/specs/2026-10-24-phase4e-bsa-design.md) · Plano: [`docs/superpowers/plans/2026-10-24-phase4e-bsa.md`](docs/superpowers/plans/2026-10-24-phase4e-bsa.md) · Checklist manual: [`docs/testing/phase4e-manual-checklist.md`](docs/testing/phase4e-manual-checklist.md)

- (4d.1) `plugin_python` (pybind11 + Python 3.14 e PyQt6 do sistema) e os seis plugins Python pequenos (DDS, formato 43, script extender, Configurator, BAIN com wizard, FNIS).
- (4d.2) `basic_games` (os jogos definidos em Python), com a detecção pela Steam e pelo Proton; a ordem de carga do Baldur's Gate 3 (LSLib) fica para quando o LSLib aceitar caminhos Unix.
- (4b) `lootcli` nativo (libloot) → ordenação com LOOT.
- (4a) Handler `nxm://` (`.desktop` + `xdg-mime`) → downloads pelo site do Nexus.
- (4c.1) Demais plugins C++ (BAIN, bundle, previews, extração de BSA, diagnósticos, FNIS, INI); (4c.3) ferramentas pelo VFS; detecção completa de jogos via `steam/`.
- (4e) Criação de BSA/BA2: o `bsapacker` do upstream com o `libbsarchpp` no Linux (o `libbsarch` é só Windows).
- (4a) Armazenamento seguro de credenciais (Nexus/Steam) via Secret Service/keyring.

## Fase 5 — Distribuição

Spec: [`docs/superpowers/specs/2026-10-24-phase5-distribuicao-design.md`](docs/superpowers/specs/2026-10-24-phase5-distribuicao-design.md) · Plano: [`docs/superpowers/plans/2026-10-24-phase5-distribuicao.md`](docs/superpowers/plans/2026-10-24-phase5-distribuicao.md) · Checklist manual: [`docs/testing/phase5-manual-checklist.md`](docs/testing/phase5-manual-checklist.md)

- AppImage (`linuxdeploy` + plugin Qt) com 7-Zip, `lootcli` e Python embutidos; só `umu-run`, FUSE 3 e a Steam com Proton ficam no host (o MO2 confere e avisa).
- CI de release (`release-linux.yml`, rascunhos), separação de símbolos de depuração, smoke tests em containers (Fedora 44, Arch, Ubuntu 26.04).
- Atualização pelo MO2 (releases do GitHub, SHA-256) e pelo Gear Lever/AppImageUpdate (zsync).
- Documentação de usuário em inglês e português (`README.md`, `README.pt-BR.md`, `docs/user/`) e de desenvolvedor (`docs/dev/building.md`).
- Correção da queda ao reiniciar no mesmo processo (`Qt::AA_ShareOpenGLContexts`; confirmação manual pendente).
- Falta: abrir o repositório (Task 10, com o usuário) e o teste manual (Task 11).

## Fase 6 — Mods do Stellar Blade e Nexus Collections

Dividida em duas subfases, ambas a partir do `main`.

- (6a) Suporte ao Stellar Blade: plugin de jogo próprio no `basic_games` (arrumação dos mods `.pak` e UE4SS na instalação, `mods.txt` do UE4SS gerado pelo perfil, saves e configs). Spec: [`docs/superpowers/specs/2026-10-25-phase6a-stellar-blade-design.md`](docs/superpowers/specs/2026-10-25-phase6a-stellar-blade-design.md) · Plano: [`docs/superpowers/plans/2026-10-25-phase6a-stellar-blade.md`](docs/superpowers/plans/2026-10-25-phase6a-stellar-blade.md) · Checklist manual: [`docs/testing/phase6a-manual-checklist.md`](docs/testing/phase6a-manual-checklist.md)
- (6b) Nexus Collections. Spec: [`docs/superpowers/specs/2026-10-25-phase6b-nexus-collections-design.md`](docs/superpowers/specs/2026-10-25-phase6b-nexus-collections-design.md) (substituída pela spec de modlists, abaixo).

## Modlists — núcleo, `.mo2list` e Collections

Spec: [`docs/superpowers/specs/2026-10-28-modlists-design.md`](docs/superpowers/specs/2026-10-28-modlists-design.md) · Checklist manual da parte 1: [`docs/testing/modlists-manual-checklist.md`](docs/testing/modlists-manual-checklist.md)

- **Parte 1 — núcleo + `.mo2list`:** implementada no branch `modlists-parte1` (exportar/importar um perfil, downloads guiados sem Premium, escolhas de FOMOD, abrir pelo gerenciador de arquivos); teste manual pendente. Detalhes e pendências: [`STATE.md`](STATE.md#modlists-parte-1--progresso).
- **Parte 2 — Collections:** importador de Nexus Collections (Skyrim SE e Stellar Blade, `ftoobp`) sobre o mesmo plano de modlist; vem depois da parte 1.
- **Depois:** importador de Wabbajack e o assistente de IA, cada um com spec própria.

## Depois da Fase 5 — correções dos testes manuais de 2026-10-24

Decisão do usuário: corrigir depois da Fase 5. A queda ao reiniciar no mesmo processo saiu daqui: foi corrigida na Fase 5 (confirmação manual pendente, [checklist](docs/testing/phase5-manual-checklist.md)). Detalhes e diagnóstico em [`STATE.md` → Pendências por fase](STATE.md#pendências-por-fase) ("Testes manuais de 2026-10-24").

- Queda em `TutorialControl::lockUI` (tutorial): investigada em 2026-11-21, não reproduzida num caminho real; sem correção.
- Helper travado (4c.2, item 3): a interface trava num `statx` dentro do mount.
- Baldur's Gate 3: versão nativa não reconhecida; save com acento no nome não gravado pelo MO2; ordem de carga sem o LSLib.
- Foco do jogo no KDE Wayland (hoje, uma regra de janela do KWin).
- ~~Log do `mo2-vfs` cheio de `ioctl` não implementados.~~ Corrigido na v2.5.2.5 (`ENOTTY` sem aviso).
- Pandora (janela) e BodySlide (prévia preta): diagnosticar.
- NieR:Automata: reconhecer a estrutura dos mods (proposta ao upstream).

## Melhorias sem fase definida

- Ícones dos executáveis: ler o ícone do recurso PE do `.exe` (`RT_GROUP_ICON`/`RT_ICON`), como já se lê a versão (`details::readPeVersionInfo`); hoje o `iconForExecutable` do Linux (`uibase`) devolve o ícone genérico `application-x-executable` do tema, e a lista do **Run** mostra o mesmo ícone para todos os programas (teste manual de 2026-10-24).

## Fora de escopo (por enquanto)

- Steam Deck / modo Gaming.
- Jogos fora da Steam (GOG/Epic via Heroic/Lutris).
- Flatpak.
