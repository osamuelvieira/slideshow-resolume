# Arquitetura

## Visão geral

```
 Resolume (thread de render)                         Thread de fundo
 ─────────────────────────────────────────────       ─────────────────────
 Pasta / Atualizar / Biblioteca → RefreshLibrary → folderDirty
 ProcessOpenGL (a cada quadro):
   1. folderDirty? → ScanImageFolder → ResetPlayback
   2. ReceiveDecodedImage ◄──────────────────────────── ImageLoader (stb_image)
        ok → next.Begin(imagem)                          decodifica PNG/JPG → RGBA
        erro → loga, pula para a seguinte
   3. RequestNextImage ─────────────────────────────►  Request(caminho)
   4. next.Step(4 MB)   envio parcial à GPU
   5. UpdateTimeline    timer e transição
   6. Draw              shader mistura current + next (e desenha o fundo)
```

## Componentes

| Arquivo | Responsabilidade |
|---|---|
| `src/Slideshow.*` | Plugin FFGL: parâmetros, ciclo de vida GL, linha do tempo, desenho |
| `src/ImageLoader.*` | Thread que decodifica imagens e gera a miniatura. Só a requisição mais recente importa |
| `src/GpuImage.*` | Textura da imagem (enviada em blocos ao longo de vários quadros) + textura da miniatura |
| `src/FolderScanner.*` | Lista as imagens da pasta em ordem natural e ignora arquivos ocultos |
| `src/Library.*` | Biblioteca: subpastas oferecidas no menu "Pasta", e a pasta Documentos do sistema |
| `src/StbImage.cpp` | Implementação do stb_image (PNG, JPG, BMP, TGA; caminhos UTF-8 no Windows) |

## Seleção de pasta (biblioteca)

A API FFGL só tem seletor de arquivo. Por isso, o plugin lista as subpastas de uma **biblioteca**
(`Biblioteca`, ou `Documentos/Slideshow` quando vazio) num parâmetro de opções, **Pasta**.

- O valor de cada opção é um hash de 24 bits do nome da pasta (`FolderOptionValue`), nunca o
  índice. Assim, uma composição salva continua apontando para a mesma pasta mesmo que outras
  pastas sejam criadas ou apagadas.
- A lista é refeita (`SetParamElements` + evento) quando a Biblioteca muda e quando se clica em
  Atualizar.
- Se o valor escolhido não existir na lista (pasta apagada, ou composição de outra máquina), ele
  aparece como `"<nome> (nao encontrada)"`, para o valor do host sempre corresponder a uma opção.
- A biblioteca padrão é criada automaticamente. No Windows, a pasta Documentos vem de
  `SHGetKnownFolderPath`, o que respeita o redirecionamento para o OneDrive.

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

## Fundo (Preto / Desfocado / Transparente)

Uma imagem com proporção diferente do canvas é desenhada inteira (fit). O que aparece em volta
dela depende do parâmetro **Fundo**:

- **Desfocado**: a própria imagem ampliada para cobrir o canvas (fill), desfocada e escurecida
  (`Brilho fundo`). O desfoque usa a **miniatura** (até 256 px), gerada na thread de fundo, que vai
  para a GPU com mipmaps: o shader lê um nível de mip (já é uma média) e suaviza com um gaussiano
  3×3. O nível vem de `Desfoque`: de ~160 a ~10 texels no lado maior, ou seja, o desfoque é
  relativo à imagem e fica igual em qualquer resolução.
- O fundo só é calculado onde aparece: fora da imagem ou sob pixels transparentes do PNG.
- Não se geram mipmaps da imagem grande. `glGenerateMipmap` numa 3840×2160 custou 26–41 ms
  num único quadro no Mac.
- **Transparente** preserva o alpha do PNG; **Preto** e **Desfocado** compõem o PNG sobre o fundo.

Custo medido (Mac, saída 6144×1536, arte 16:9, ou seja, 56% do canvas é fundo): pior quadro
≈ 7 ms com Preto e ≈ 11 ms com Desfocado, incluindo o `glFinish` do teste. Com arte que ocupa o
canvas inteiro, o desfoque não custa nada.

## Memória

- GPU: até 2 imagens (current + next), cada uma com sua miniatura (~256 KB). Uma imagem 6144×1536 RGBA ocupa ≈ 38 MB, então o total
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
  python3 tests/render/make_images.py /tmp/lib/Avisos
  ./build/render_test build/Slideshow.bundle/Contents/MacOS/Slideshow /tmp/lib/Avisos 1 0.2 4.3
  ```
  Argumentos extras: `[largura] [altura] [fundo 0/1/2]`. Com `RENDER_TEST_SNAPSHOT=/tmp/q.ppm`,
  o último quadro é salvo (`sips -s format png /tmp/q.ppm --out /tmp/q.png` para abrir).
  O teste usa a pasta-mãe como Biblioteca e seleciona a pasta no menu. Imprime a cor no centro e
  na borda a cada 0,1 s e o pior quadro. Esperado: fade-in, troca a
  cada 1 s, `02b_quebrada.png` pulada, quadrado azul com barras pretas (fit), volta ao vermelho.
