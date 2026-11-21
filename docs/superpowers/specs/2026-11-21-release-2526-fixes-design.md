# Correções para a release v2.5.2.5 — design curto

Data: 2026-11-21 · Branch: `fix-release-2526` (a partir da `main` `9983508`) · Status: aprovado pelo usuário

## Intenção

Deixar a v2.5.2.5 boa para outras pessoas, e não só para o uso do autor. Para isso, corrigir
três defeitos conhecidos que um usuário novo encontra: links e modlists que deixam de abrir,
a queda no tutorial da primeira abertura e o log ilegível do `mo2-vfs`.

- **Não-objetivos:** o foco do jogo no KDE Wayland (em espera, até o teste real com o Skyrim
  pelo MO2; ver a seção 4), a interface travada num `statx` com o helper travado, BG3,
  Pandora/BodySlide e NieR:Automata.
- **Anti-objetivo:** qualquer mudança que faça o MO2 tomar associações de outro programa ou
  mexer na configuração do desktop do usuário sem ele pedir.

## 1. Registro `nxm://` e `.mo2list` tomado por outro AppImage

**Hoje:** `nxmhandler::registerHandler(force=false)` roda a cada abertura. Quando o handler
padrão já é o nosso `.desktop` (`decide()` devolve `WriteFile`), o MO2 regrava o `Exec` com o
AppImage que está rodando. Um AppImage aberto de `~/Downloads` ou de um worktree de teste toma o
registro, que quebra quando esse arquivo é movido (Gear Lever) ou apagado. Isso aconteceu de
verdade na máquina do autor: o `nxm` apontava para `~/Downloads/…2.5.2.2` e o `.mo2list` para
um worktree apagado.

**Abordagens consideradas:**
- **A.** Regravar só se o programa do `Exec` não existe mais, ou com `force`. Resolve o caso do
  Gear Lever, mas uma versão mais nova em outra pasta não assume enquanto a antiga existir.
- **B (escolhida pelo usuário).** O mesmo que A, e também regravar quando a versão que está
  rodando é **mais nova** que a gravada no `.desktop`.
- **C.** Só registrar pelo botão das configurações. Foi descartada porque o registro não se
  conserta sozinho depois que o Gear Lever move o arquivo.

**Design (B):**
- Os dois `.desktop` (nxm e mo2list) passam a ter a chave `X-ModOrganizer-Version=<versão>`,
  com a versão do MO2 que escreveu o arquivo (`createVersionInfo()`).
- Com `WriteFile` (o padrão já é o nosso) e sem `force`, o arquivo só é regravado quando
  vale uma destas condições:
  - o `.desktop` não existe ou não é legível;
  - o programa do `Exec` (primeiro argumento: o AppImage, ou o executável e o `distrobox`)
    não existe mais;
  - a versão gravada falta (arquivo escrito por uma versão anterior a esta mudança, que conta
    como mais antiga) ou é **menor** que a versão em execução.
  Com a mesma versão e o programa existindo, nada muda; o log em debug diz o porquê.
- `force=true` (o botão) e `WriteFileAndSetDefault` (sem handler padrão) continuam gravando
  sempre. `None` (o handler é de outro programa) continua sem mexer em nada.
- A lógica fica numa função pura testável (o conteúdo atual do arquivo, a existência do alvo e
  a versão em execução entram; a decisão de regravar sai), como já é o `decide()`.
- Testes: tabela da decisão (cada condição acima, versões iguais, maior e menor, chave
  ausente, `Exec` com aspas e espaços) e a presença da chave nos dois conteúdos gerados.

## 2. Queda em `MOBase::TutorialControl::lockUI`

**Hoje:** SIGSEGV visto uma vez (2026-10-24, chamado pelo QML do tutorial). O core dump não
existe mais. `lockUI` usa `m_TutorialView` e o `rootObject()` dele sem conferir nada.

**Design:**
1. Reproduzir antes: abrir o tutorial no AppImage atual (primeira abertura de uma instância e
   o menu de tutoriais), passando pelos passos e fechando no meio, para achar a pilha.
2. Corrigir a causa encontrada, com uma proteção contra `m_TutorialView` ou `rootObject()`
   nulos em `lockUI` (e nos métodos vizinhos que o QML chama).
3. Se o defeito também existir no upstream, anotar no STATE para propor a ele.
4. Se não der para reproduzir, avisar o usuário antes de mudar o código. Proteger às cegas
   não é aceitável sem esse OK.

## 3. Log do `mo2-vfs` cheio de `ioctl` não implementados

**Hoje:** `impl Filesystem for Vfs` (`mo2-vfs/src/fs.rs`) não implementa `ioctl`. O
`fuser` 0.18 responde como não implementado e grava um aviso a cada chamada (mais de 8 mil linhas
numa sessão curta do BG3: `FS_IOC_GETFLAGS`, `VFAT_IOCTL_READDIR_BOTH` do Wine).

**Design (um único caminho sensato):** implementar `ioctl` respondendo `ENOTTY` sem aviso, que
é o que um sistema de arquivos sem esses `ioctl` devolve e o Wine já trata. Teste de integração:
um `ioctl(FS_IOC_GETFLAGS)` num arquivo montado devolve `ENOTTY`. Se houver um teste que
capture o log, ele também confere que nada foi gravado.

## 4. Foco do jogo no KDE Wayland (em espera)

Teste rápido de 2026-11-21 (Plasma 6.8.2, Bloco de Notas do Wine por `umu-run`, regra do
KWin desligada): a janela pegou o foco **com e sem** token de ativação XDG. O KWin emite o
token (`kwin-*`). Falta o teste real (Skyrim + SKSE pelo MO2, sem a regra). Se o problema
voltar, testar o token no próprio MO2. Se o token não resolver, a alternativa B é oferecer a
regra do KWin pelo MO2, com o consentimento do usuário.

## Fica com quem implementa

Nomes das funções, onde a versão é lida e o formato exato do log.
