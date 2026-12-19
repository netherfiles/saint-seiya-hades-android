# CDZ Hades — launcher Android (Frente 4, rodada 1)

Projeto Android mínimo, compilável, pronto pra integrar o runtime recompilado.
Não edita o upstream.

- Pacote `com.nacho.cdzhades`, arm64-v8a, minSdk 29 / targetSdk 35, AGP 8.7.3,
  sem dependências (Activity pura, UI programática).
- Landscape fullscreen imersivo, arte do professor
  (`res/drawable-nodpi/launcher_arte.jpg`, cópia de
  `../../launcher-arte-professor.jpg`, 739×415) como fundo `centerCrop`
  com gradiente escuro esquerda→direita + vinheta inferior.
- Status do jogo: procura `.chd` (preferido) e `.iso` em `/sdcard/CDZHades`
  e subpastas (profundidade 2), mostra nome/tamanho; sem permissão de
  arquivos, o botão vira "Liberar arquivos" (tela de All Files Access).
  Pasta criada na primeira abertura com permissão.
- Botão **Jogar**: valida o jogo, grava `cdz-options.txt` + linha em
  `cdz-launcher.txt` na pasta do jogo e avisa que o runtime entra na
  próxima rodada — **não finge abrir o jogo**. Ponto de integração:
  `MainActivity.launchGame(File)`.
- Seletor de driver (salvo em SharedPreferences e em `cdz-options.txt`):
  - `system` — Sistema
  - `radv_cc87fdf` — RADV Xclipse cc87fdf, **padrão/rollback**
  - `radv_1fb017b` — RADV novo 1fb017b, **experimental** (no Rev2 deixou
    mapa/ambiente invisível; aqui entra só como opção, nunca padrão)
- **60 FPS indicado** na tela e gravado (`fps_target=60`, `refresh_hz=60`).

## Ainda não entra nesta rodada (honesto)
- Runtime nativo recompilado (outras frentes) — Jogar não abre o jogo ainda.
- Binários dos drivers RADV **não embutidos** neste APK de casca: o seletor
  grava a escolha; o loader privado + `.so` do Rev2 entram junto com o
  nativo (ver `app/src/main/assets/drivers/README.txt`).
- Abas Logs/Dados/Créditos, HUD touch e idioma pt/en/es do plano completo.

## Build
```sh
./build.sh            # assembleDebug com o toolchain da casa
# APK: app/build/outputs/apk/debug/app-debug.apk
```
Usa `~/workspace/toolchains/{jdk,android-sdk,gradle-8.10.2}` e o cache
`~/workspace/.gradle-home` (mesmo do Revelations 2), `--offline`.
