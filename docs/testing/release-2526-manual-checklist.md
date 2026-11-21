# v2.5.2.5 — checklist manual

Spec: [`../superpowers/specs/2026-11-21-release-2526-fixes-design.md`](../superpowers/specs/2026-11-21-release-2526-fixes-design.md) · Plano: [`../superpowers/plans/2026-11-21-release-2526-fixes.md`](../superpowers/plans/2026-11-21-release-2526-fixes.md)

**Ambiente:** Bazzite (KDE Plasma 6), MO2 pelo AppImage v2.5.2.5 (`appimage-out/`), no host. Os
dois `.desktop` ficam em `~/.local/share/applications/org.modorganizer.ModOrganizer2.nxm.desktop`
e `org.modorganizer.ModOrganizer2.mo2list.desktop`; confira o `Exec=` e o
`X-ModOrganizer-Version=` deles com `grep -E '^(Exec|X-ModOrganizer-Version)=' <arquivo>`.

## 1. Registro `nxm://` e `.mo2list` (spec §1)

- [ ] Rode o AppImage novo a partir de `~/Downloads`, integre-o pelo Gear Lever (que o move) e
      abra o MO2 pela versão do Gear Lever. Esperado: o `Exec` dos dois `.desktop` aponta para o
      caminho do Gear Lever, e `X-ModOrganizer-Version=2.5.2.5`.
- [ ] Com o registro de uma versão igual apontando para um AppImage que existe, abra um segundo
      AppImage da mesma versão em outra pasta. Esperado: o `Exec` dos dois `.desktop` não muda.
- [ ] Clique num link `nxm://` no navegador e abra um `.mo2list` pelo gerenciador de arquivos.
      Esperado: os dois abrem o MO2 (ou chegam ao MO2 já aberto).

## 2. Tutorial (spec §2)

`lockUI`, `simulateClick` e `waitForTabOpen` agora ignoram a chamada quando a view do tutorial
já foi descartada por `finish()` (STATE, "Testes manuais de 2026-10-24", item 2). O caminho real
da queda não foi achado: este roteiro passa pelos candidatos. Se cair, guarde a pilha
(`coredumpctl info`).

- [ ] **Help → Tutorials → First Steps**: avance alguns passos e cancele num passo que espera
      clique. Depois troque de aba na janela principal. Esperado: o MO2 não cai.
- [ ] Cancele no passo "You have to download and install at least one mod" e instale um mod logo
      em seguida. Esperado: o MO2 não cai.
- [ ] Termine um tutorial até o fim e abra a informação de um mod duas vezes. Esperado: o MO2 não
      cai.
- [ ] Abra uma instância nova (o tutorial da primeira abertura) e feche-o no meio. Esperado: o
      MO2 não cai.

## 3. Log do `mo2-vfs` (spec §3)

- [ ] Rode um jogo pelo MO2 (de preferência pelo Proton) e depois procure `ioctl` no log do
      `mo2-vfs` (`<instância>/logs/`). Esperado: nenhuma linha `[Not Implemented] ioctl`.

## 4. Instalação segura (spec §5)

A pasta privada (abordagem B) serve só à extração dos arquivos para os instaladores: o `TMPDIR`
do processo não muda, e os plugins Python e os programas abertos pelo MO2 continuam no `/tmp`.

- [ ] Instale um mod FOMOD real (com imagens e readme). Esperado: a instalação funciona, as
      imagens e o readme aparecem, e enquanto o diálogo do FOMOD está aberto os arquivos
      extraídos ficam em `/tmp/mo2-XXXXXX/` (`ls -ld /tmp/mo2-*` mostra `drwx------`, com um
      `owner.pid` dentro), e não soltos em `/tmp`. Feche o MO2 normalmente: a pasta some.
- [ ] Instale `deps/archive/tests/data/traversal.zip` como mod. Esperado: o MO2 avisa das três
      entradas recusadas (`escape-rel.txt`, `/tmp/mo2-archive-escape-abs.txt`,
      `escape-deep.txt`), o mod tem só `ok.txt` e `good/file.txt`, e não aparece nada fora da
      pasta do mod (nem `/tmp/mo2-archive-escape-abs.txt`).
- [ ] Rode um jogo pelo MO2 e confira o `TMPDIR` do processo do jogo:
      `tr '\0' '\n' < /proc/<pid>/environ | grep TMPDIR`. Esperado: o mesmo `TMPDIR` da sessão
      (ou nenhum), como antes desta versão.
- [ ] Com o MO2 aberto, clique num link `nxm://`. Esperado: o link chega ao MO2 já aberto.
- [ ] Mate o MO2 (`kill -9 <pid>`) e abra-o de novo. Esperado: a pasta `/tmp/mo2-*` do processo
      morto é apagada na nova abertura.
