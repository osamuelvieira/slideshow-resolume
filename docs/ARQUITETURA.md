# Arquitetura

## Visão geral

```
 Resolume (thread de render)                         Thread de fundo
 ─────────────────────────────────────────────       ─────────────────────
 SetTextParameter("Imagens")  → folderDirty
 ProcessOpenGL (a cada quadro):
   1. folderDirty? → ScanImageFolder → ResetPlayback
   2. ReceiveDecodedImage ◄──────────────────────────── ImageLoader (stb_image)
        ok → next.Begin(imagem)                          decodifica PNG/JPG → RGBA
        erro → loga, pula para a seguinte
   3. RequestNextImage ─────────────────────────────►  Request(caminho)
   4. next.Step(4 MB)   envio parcial à GPU
   5. UpdateTimeline    timer e transição
   6. Draw              shader mistura current + next
```

## Componentes

| Arquivo | Responsabilidade |
|---|---|
| `src/Slideshow.*` | Plugin FFGL: parâmetros, ciclo de vida GL, linha do tempo, desenho |
| `src/ImageLoader.*` | Thread que decodifica imagens. Só a requisição mais recente importa |
| `src/GpuImage.*` | Uma textura GL. Recebe a imagem em blocos ao longo de vários quadros |
| `src/FolderScanner.*` | Lista as imagens da pasta em ordem natural e ignora arquivos ocultos |
| `src/StbImage.cpp` | Implementação do stb_image (PNG, JPG, BMP, TGA; caminhos UTF-8 no Windows) |

## Linha do tempo

Existem dois slots: **current** (no ar) e **next** (a próxima imagem, carregando ou pronta).

- Um slide começa quando a transição de entrada começa. A próxima transição começa
  `Tempo (s)` depois disso.
- A transição dura `min(Transicao, Tempo)` segundos, e com 0 a troca é um corte seco.
- Se a próxima imagem não estiver pronta no momento da troca (disco lento), a atual continua
  no ar e a troca acontece assim que ela ficar pronta.
- A primeira imagem entra com um fade a partir do fundo preto.
- Ao trocar de pasta, a imagem no ar continua visível e faz crossfade para a primeira imagem
  da nova pasta. Nunca há flash preto no telão.
- Se todas as imagens falharem, o plugin para de tentar até a pasta ser escolhida de novo.
- O relógio é o `std::chrono::steady_clock`. Ele não depende do tempo do clipe nem do deck
  aberto.

## Memória

- GPU: até 2 texturas (current + next). Uma imagem 6144×1536 RGBA ocupa ≈ 38 MB, então o total
  fica em ≈ 76 MB, qualquer que seja o número de imagens na pasta.
- CPU: no máximo uma imagem decodificada aguardando envio.
- O envio para a GPU é feito em blocos de 2 MB por quadro (~18 quadros por imagem 6144×1536).
  Medido com `render_test` num Mac M-series: quadro típico ≈ 5–6 ms, com picos ocasionais de
  10–17 ms (inclui o `glFinish` do teste). Ainda falta medir no Windows. Se houver queda de
  frame lá, a próxima etapa é o envio assíncrono via PBO.

## Ciclo de vida GL

- `InitGL`: compila o shader e lê `GL_MAX_TEXTURE_SIZE` (imagens maiores são recusadas com log).
- `DeInitGL`: libera as texturas e guarda o índice atual. Num novo `InitGL`, o slideshow
  retoma da mesma imagem.

## Compatibilidade de composições salvas

O Resolume salva os valores dos parâmetros **pelo nome**. Por isso:
- nunca renomear nem reordenar parâmetros já lançados (enum `ParamIndex`);
- usar nomes de parâmetros só em ASCII, sem acentos;
- adicionar parâmetros novos sempre no fim do enum.

## Testes

- `ctest --test-dir build`: testes unitários do `FolderScanner` (ordenação e filtros).
- `build/render_test` (só macOS): host FFGL fora da tela. Exemplo:
  ```bash
  python3 tests/render/make_images.py /tmp/imgs
  ./build/render_test build/Slideshow.bundle/Contents/MacOS/Slideshow /tmp/imgs/01_vermelho.tga 1 0.2 4.3
  ```
  Imprime a cor no centro e na borda a cada 0,1 s e o pior quadro. Esperado: fade-in, troca a
  cada 1 s, `02b_quebrada.png` pulada, quadrado azul com barras pretas (fit), volta ao vermelho.
