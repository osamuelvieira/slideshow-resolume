# CLAUDE.md — guia de desenvolvimento

Plugin FFGL (source) para **Resolume Arena 7.x** que exibe um slideshow de imagens de uma pasta,
com timer próprio. Substitui o Autopilot do Resolume, que para quando o operador troca de deck (aba)
e pode disparar clipes indesejados com "Play Next Clip". Contexto completo em [ROADMAP.md](ROADMAP.md).

## Regras do repositório

- **Cada alteração é um commit.** Commits pequenos e focados, mensagem em português no formato
  `tipo: descrição` (`feat`, `fix`, `docs`, `build`, `ci`, `refactor`, `test`, `chore`).
- **Cada recurso novo é um release.** Ao concluir um recurso: atualizar `CHANGELOG.md`, marcar o
  item no `ROADMAP.md` e a versão em
  `CMakeLists.txt` (`project(... VERSION x.y.z)`), commitar, criar a tag `vX.Y.Z` e dar push da tag.
  O GitHub Actions compila Windows + macOS e publica o release com os binários anexados.
  - Recurso novo → incrementa MINOR (`0.2.0` → `0.3.0`). Correção → PATCH (`0.3.0` → `0.3.1`).
- Trabalho direto na branch `main` (projeto de um mantenedor só).
- Repositório: https://github.com/osamuelvieira/slideshow-resolume

## Plataformas-alvo

- **Produção: Windows x64** (máquina do culto). Toda decisão deve priorizar estabilidade no Windows.
- macOS universal (arm64 + x86_64): máquina de desenvolvimento.
- Composição atual: **6144×1536**, mas o plugin deve funcionar em qualquer resolução.

## Estrutura

```
src/                  código do plugin (ver docs/ARQUITETURA.md)
external/ffgl/        FFGL SDK oficial da Resolume (submódulo git)
external/stb/         stb_image.h (decodificação de imagens, vendorizado)
cmake/                arquivos auxiliares de build (Info.plist, .def)
tests/                testes unitários e host de render headless (macOS)
docs/                 arquitetura, guia do operador
.github/workflows/    CI (build Win/macOS + release em tags v*)
```

## Build

```bash
git submodule update --init --recursive

# macOS (universal)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# → build/Slideshow.bundle

# Windows (Visual Studio 2022 ou mais novo, x64)
cmake -S . -B build -A x64
cmake --build build --config Release
# → build/Release/Slideshow.dll
```

Testes (ver [docs/ARQUITETURA.md](docs/ARQUITETURA.md#testes)):

```bash
ctest --test-dir build                       # unitários
python3 tests/render/make_images.py /tmp/imgs  # imagens de teste
./build/render_test build/Slideshow.bundle/Contents/MacOS/Slideshow /tmp/imgs/01_vermelho.tga
```

Antes de cada release: build limpo, `ctest` e `render_test` (incluindo `--grande` para medir o
pior quadro com 6144×1536). Não há como testar no Windows localmente; o CI garante que compila.

Instalar: copiar o binário para `Documentos/Resolume Arena/Extra Effects/` e reiniciar o Arena.
No macOS, `cmake --install build` faz isso automaticamente.

## Convenções técnicas

- FFGL 2.x, OpenGL 4.1 core (`#version 410 core`), C++17.
- Nunca bloquear a thread de render: leitura/decodificação de imagens em thread de fundo,
  upload de textura no `ProcessOpenGL` (thread GL).
- Manter apenas poucas texturas na GPU (atual, próxima) — imagens de 6144×1536 ≈ 38 MB cada.
- Timer baseado em relógio próprio (`std::chrono::steady_clock`), não no tempo do host.
- O contexto GL deve ser devolvido em estado padrão (usar os `Scoped*Binding` do ffglex).
- Falhas (pasta vazia, imagem corrompida) nunca derrubam o plugin nem geram tela preta inesperada.
- Textos voltados ao operador (nomes de parâmetros, docs) em português; código em inglês.
- **Nomes de parâmetros são a chave de salvamento das composições**: nunca renomear/reordenar
  os já lançados; só ASCII (sem acentos); novos parâmetros sempre no fim do enum `ParamIndex`.
