# Arquitetura

## Visão geral

```
 Resolume (thread de render)                         Thread de fundo
 ─────────────────────────────────────────────       ─────────────────────
 Pasta (texto) / Escolher pasta → folderDirty;  Atualizar → refreshRequested
 ProcessOpenGL (a cada quadro):
   1. folderDirty? → ScanImageFolder → ResetPlayback
      refreshRequested? → ScanImageFolder → ApplyFolderChange (imagem no ar continua)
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
| `src/FolderScanner.*` | Lista as imagens da pasta (com tamanho e data) em ordem natural e ignora arquivos ocultos |
| `src/Playlist.*` | Funções puras da ordem aleatória (volta nova, mesclagem com a pasta) |
| `src/FolderPicker*` | Janela de pastas nativa (Windows: IFileOpenDialog, macOS: NSOpenPanel), sem bloquear |
| `src/StbImage.cpp` | Implementação do stb_image (PNG, JPG, BMP, TGA; caminhos UTF-8 no Windows) |

## Seleção de pasta

A API FFGL só tem seletor de **arquivo**, não de pasta. Por isso:

- **Pasta** é um parâmetro de texto com o caminho completo da pasta. Fica salvo na composição, e o
  caminho pode ser colado (aspas e espaços nas pontas são removidos).
- **Escolher pasta** abre a janela de pastas **do próprio sistema** (`FolderPicker`):
  - Windows: `IFileOpenDialog` com `FOS_PICKFOLDERS`, numa thread própria (COM STA) e sem janela
    dona, para não desabilitar a janela do Resolume;
  - macOS: `NSOpenPanel` com `beginWithCompletionHandler` na main queue, que não bloqueia.
  - O resultado fica num estado compartilhado (`shared_ptr`, porque a janela pode viver mais
    que a instância do plugin). `PollFolderPicker()` o recolhe a cada quadro e quando o host lê
    os parâmetros, aplica a pasta e dispara `FF_EVENT_FLAG_VALUE` para o Resolume mostrar e
    salvar o novo caminho.
- Depois de ler a pasta, o nome de exibição do parâmetro vira "Pasta (N imagens)"
  (`SetParamDisplayName`).
- Não existe diretório padrão: sem pasta, o slideshow fica desligado.

## Atualizar (releitura da pasta)

O plugin **não vigia a pasta**: a v0.9.0 tinha uma thread que relia a pasta a cada segundo, mas
ela foi removida na v0.9.1 para manter o plugin o mais simples possível durante o culto (custo
medido era ≈ 80 µs por leitura de 30 arquivos, mas é uma thread e um caso de arquivo em cópia a
menos). A pasta só é lida ao escolhê-la e ao apertar **Atualizar**.

- **Atualizar** lê a pasta na thread de render (é rápido e só acontece no clique) e chama
  `ApplyFolderChange`, que monta a playlist nova; `ReplacePlaylist` reencontra **pelo caminho** a
  imagem no ar, a que está carregada em `next`, a que está decodificando e a desejada:
  - a imagem no ar nunca sai do ar: se o arquivo foi apagado, ela termina o seu tempo
    (`Index() == -1`, a posição some de "Proxima em") e o show segue com a imagem que vinha depois;
  - uma imagem já carregada (ou em decodificação) cujo arquivo foi **substituído** (tamanho ou
    data diferentes, `ImageFile`) é descartada e lida de novo;
  - durante uma transição, as duas imagens continuam; o que vem depois é decidido no fim dela;
  - pasta vazia: a última imagem fica no ar, "Proxima em" mostra `sem imagens`.
- Atualizar não recomeça da primeira imagem; para isso existe **Reiniciar**.

## Ordem e Loop

- `folderFiles` é a pasta em ordem natural; `files` é a **playlist** (igual, ou embaralhada).
  Todos os índices (`current`, `next`, `wantedIndex`, `loadingIndex`) se referem a `files`.
- `Following(i)` / `Preceding(i)` dão a imagem seguinte/anterior: com Loop desligado, `-1` depois
  da última (fim do show: `wantedIndex = -1`, nada é carregado e "Proxima em" mostra `fim (n/n)`).
  Religar o Loop retoma de onde parou. Anterior/Proxima param na primeira/última imagem.
- **Aleatoria**: ao passar da última imagem, `Following` sorteia a volta nova (`NewRound`), que
  não começa com a imagem no ar. Como a lista muda enquanto a última imagem da volta ainda está no
  ar, ela perde o índice e fica marcada com `lastOfRound` (mostra `n/n`). Limitação: **Anterior**
  na primeira imagem da volta vai para a última da volta nova, não para a da volta anterior.
- Arquivo quebrado no começo da volta nova faria a imagem no ar se repetir logo em seguida: nesse
  caso ela é trocada de lugar com uma posição posterior da volta.
- Mudar **Ordem** no meio do show: na aleatória, a imagem no ar vira a 1ª da volta e o resto é
  sorteado (`ShuffledAfter`); por nome, a lista volta à ordem natural e segue da imagem no ar.
- Na aleatória, arquivos novos entram em posições sorteadas **depois** da imagem no ar
  (`MergeShuffled`), para aparecerem ainda nesta volta; os demais mantêm a ordem.
- Ordem e Loop são aplicados na thread GL (`orderDirty`/`loopDirty`), junto com a playlist.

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
- Se todas as imagens falharem, o plugin para de tentar até a pasta mudar (ou **Atualizar**).
- O relógio é o `std::chrono::steady_clock`. Ele não depende do tempo do clipe nem do deck
  aberto.

## Controles manuais e contagem regressiva

- **Anterior / Proxima** (`StepBy`) e **Reiniciar** (`GoTo(0)`) escolhem a imagem desejada
  (`wantedIndex`) e ligam `advanceNow`: ela entra com a transição normal assim que estiver
  pronta, e o timer recomeça. A imagem que estava carregada para outro índice é descartada.
- Apertar durante uma transição a conclui na hora antes de seguir.
- Toques seguidos somam mesmo antes de a imagem carregar (a base é `wantedIndex` enquanto
  `advanceNow` estiver ligado). Arquivo quebrado é pulado no sentido do toque (`direction`).
- Se o destino é a própria imagem no ar (pasta com uma imagem, Reiniciar já na primeira), só
  o timer recomeça.
- **Pausar** é um botão (evento) que alterna, e não um liga/desliga: assim uma composição salva
  durante a pausa nunca abre pausada. Pausado, o tempo do slide fica congelado em `pausedAt`;
  uma transição já em andamento termina normalmente. O nome do botão vira
  "Continuar (pausado)" (`SetParamDisplayName`).
- **Proxima em** é um parâmetro de texto só de leitura: `7 s (3/8)`, `pausado - 7 s (3/8)`,
  `carregando (3/8)`, `imagem unica (1/1)`, `sem imagens` ou `-`. O texto é recalculado a cada
  quadro e, quando muda (cerca de uma vez por segundo), o plugin dispara `FF_EVENT_FLAG_VALUE`
  para o Resolume reler. Edições no campo são ignoradas.

## Ajuste (enquadramento)

`PlaceImage` calcula, na CPU, a escala da imagem (fração da saída que ela ocupa em cada eixo) e
um deslocamento do centro; o shader só aplica `p = (uv - 0.5 - offset) / escala + 0.5`.

- **Inteira (Fit)**: escala ≤ 1 num eixo, imagem inteira (padrão).
- **Preencher (Fill)**: escala ≥ 1 num eixo, cobre a saída e corta as sobras.
- **Esticar (Stretch)**: escala 1 nos dois eixos.
- **Original (1:1)**: escala = tamanho da imagem / tamanho da saída. Quando a diferença de
  tamanho é ímpar, a borda cairia em meio pixel e a imagem sairia levemente borrada; o
  deslocamento de meio pixel alinha cada pixel da imagem a um pixel da saída. Imagem maior que
  a saída é cortada nas bordas.

O fundo desfocado sempre usa a escala de Fill, qualquer que seja o Ajuste.

## Tipos de transição

O parâmetro **Tipo transicao** escolhe o efeito; o shader recebe o progresso (`mixAmount`, 0..1),
o tipo e o sentido (`transitionDir`). Cada slot é amostrado numa posição da saída
(`sampleSlot(pos, ...)`), o que permite deslocar a imagem inteira, fundo incluído.

- **Crossfade**: `mix(A, B, t)`, linear (igual às versões anteriores).
- **Corte**: a duração vira 0 na linha do tempo; o parâmetro Transicao (s) fica escondido.
- **Fade pelo preto**: na primeira metade A vai ao preto, na segunda B sai do preto. Com Fundo =
  Transparente, passa pelo transparente.
- **Empurrar (Push)**: B entra pela direita e empurra A para a esquerda, com aceleração suave
  (`smoothstep`). Cada pixel lê só um dos slots.
- **Cortina (Wipe)**: uma borda suave (4% da largura) atravessa da esquerda para a direita.
- O sentido é guardado quando a transição começa (`transitionDir = direction`): depois de
  **Anterior**, Push e Wipe vão da direita para a esquerda.

Custo medido (Mac, 6144×1536, Fundo Desfocado): pior quadro ≈ 5 ms com Push ou Wipe.

## Fundo (Preto / Desfocado / Transparente)

Uma imagem que não ocupa o canvas inteiro (Ajuste Inteira ou Original) deixa espaço em volta.
O que aparece ali depende do parâmetro **Fundo**:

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

## Arte sem pasta (miniatura do clipe)

O FFGL não permite que o plugin entregue um ícone ou miniatura ao Resolume: a miniatura do clipe
é tirada do que o plugin desenha logo que o clipe é criado, quando ainda não há pasta. Por isso,
com **Pasta** vazia, o shader desenha uma arte própria (`placeholderArt`): fundo escuro, três
fotos empilhadas com uma paisagem e "SLIDESHOW" numa fonte de pixels 5×7 guardada no próprio
shader. É toda procedural: nenhuma textura, nenhum arquivo, mesmo custo em qualquer resolução, e
mantém a proporção (unidades quadradas centradas na saída). Com uma pasta escolhida, o ramo da
arte nunca roda e a saída é exatamente a de antes. Depois de escolher a pasta, *Thumbnail →
Update* no clipe troca a miniatura pela imagem no ar.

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

- `ctest --test-dir build`: testes unitários do `FolderScanner` (ordenação e filtros) e da
  playlist aleatória.
- `build/render_test` (só macOS): host FFGL fora da tela. Exemplo:
  ```bash
  python3 tests/render/make_images.py /tmp/lib/Avisos
  ./build/render_test build/Slideshow.bundle/Contents/MacOS/Slideshow /tmp/lib/Avisos 1 0.2 4.3
  ```
  Argumentos extras: `[largura] [altura] [fundo 0/1/2] [ajuste 0/1/2/3] [tipo transicao 0..4] [ordem 0/1] [loop 1/0]`. Com `RENDER_TEST_SNAPSHOT=/tmp/q.ppm`,
  o último quadro é salvo (`sips -s format png /tmp/q.ppm --out /tmp/q.png` para abrir).
  O teste preenche o parâmetro Pasta com a pasta dada. Imprime a cor no centro e na borda a cada
  0,1 s e o pior quadro. Esperado: fade-in, troca a
  cada 1 s, `02b_quebrada.png` pulada, quadrado azul com barras pretas (fit), volta ao vermelho.
- Botões em tempos definidos, com o texto de "Proxima em" em cada linha:
  ```bash
  RENDER_TEST_ACOES="1.2:proxima,3:pausar,5.5:pausar,6.3:anterior,7.5:reiniciar" \
    ./build/render_test build/Slideshow.bundle/Contents/MacOS/Slideshow /tmp/lib/Avisos 3 0.2 9
  ```
  Ordem e Loop também mudam no tempo: `nome`, `aleatoria`, `loop`, `semloop`
  (ex.: `RENDER_TEST_ACOES="1.5:semloop,4.5:loop,5.2:aleatoria"`).
- Atualizar: rodar o `render_test`, criar/apagar arquivos na pasta em paralelo e apertar o botão
  (ex.: `( sleep 1; rm pasta/01_vermelho.tga ) & RENDER_TEST_ACOES="5:atualizar" ./build/render_test ...`).
