# Changelog

Todas as mudanças relevantes deste projeto. Formato baseado em
[Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/), versionamento [SemVer](https://semver.org/lang/pt-BR/).

## [Não lançado]

## [0.10.0] - 2026-12-06

Miniatura do clipe.

### Adicionado
- Sem pasta escolhida, o plugin mostra uma arte própria (fotos empilhadas e o nome
  "SLIDESHOW") em vez de preto. Como o Resolume tira a miniatura do clipe do que o plugin
  desenha ao ser criado, todo clipe novo do Slideshow já nasce com uma miniatura reconhecível
  na grade. Com uma pasta escolhida, nada muda no que vai para o telão.
- Para a miniatura mostrar uma das suas imagens: com ela no ar, botão direito no clipe →
  **Thumbnail** → **Update**.

### Alterado
- Apagar o caminho em **Pasta** agora mostra essa arte na saída, em vez de preto.

## [0.9.1] - 2026-12-06

### Removido
- Recarga automática da pasta. Para o plugin ficar o mais leve e simples possível durante o
  culto, ele não vigia mais a pasta: depois de mexer nas imagens, clique em **Atualizar**.
  O Atualizar continua relendo a pasta **sem cortar a imagem no ar** (imagens novas entram,
  apagadas saem, substituídas são lidas de novo; com a pasta vazia, a última imagem fica no ar).

## [0.9.0] - 2026-12-06

Gestão da pasta.

### Adicionado
- **Recarga automática**: o plugin relê a pasta sozinho a cada segundo. Imagens novas, apagadas
  ou substituídas entram no slideshow em cerca de 2 segundos, **sem cortar a imagem no ar**:
  - uma imagem apagada enquanto está no ar termina o seu tempo normalmente;
  - um arquivo ainda sendo copiado só entra quando a cópia termina;
  - se a pasta ficar vazia, a última imagem continua no telão até chegarem imagens novas.
- Parâmetro **Ordem**: `Nome do arquivo` (padrão, igual às versões anteriores) ou `Aleatoria`.
  A ordem aleatória é sorteada de novo a cada volta, mostra cada imagem uma vez por volta e
  nunca abre a volta com a imagem que acabou de passar.
- Parâmetro **Loop** (ligado por padrão). Desligado, o slideshow para na última imagem e
  **Proxima em** mostra `fim (8/8)`; **Anterior**/**Proxima** param na primeira/última imagem.
- Por serem parâmetros novos, **Ordem** e **Loop** aparecem no fim do painel.

### Alterado
- **Atualizar** não recomeça mais da primeira imagem: relê a pasta na hora, do mesmo jeito que a
  recarga automática. Para voltar ao começo, use **Reiniciar**.
- **Reiniciar** na ordem aleatória começa uma volta nova, com outro sorteio.

## [0.8.0] - 2026-12-06

Tipos de transição.

### Adicionado
- Parâmetro **Tipo transicao**: como uma imagem vira a outra.
  - `Crossfade` (padrão, igual às versões anteriores)
  - `Corte`: troca seca (o parâmetro **Transicao (s)** some do painel)
  - `Fade pelo preto`: a imagem atual escurece até o preto e a próxima clareia a partir dele
  - `Empurrar (Push)`: a próxima imagem entra pela direita e empurra a atual para fora
  - `Cortina (Wipe)`: uma borda suave atravessa a tela da esquerda para a direita
- Com **Anterior**, Push e Wipe vão no sentido contrário (a imagem volta pela esquerda).
- Por ser um parâmetro novo, aparece no fim do painel, depois de **Ajuste**.

## [0.7.0] - 2026-12-06

Enquadramento.

### Adicionado
- Parâmetro **Ajuste**: como a imagem ocupa a saída.
  - `Inteira (Fit)` (padrão, igual às versões anteriores): imagem inteira, com o **Fundo** em volta
  - `Preencher (Fill)`: cobre a saída inteira e corta o que sobra
  - `Esticar (Stretch)`: cobre a saída inteira, distorcendo a proporção
  - `Original (1:1)`: tamanho real em pixels, centralizada e nítida (cada pixel da imagem cai
    num pixel da saída); o que sobra segue o **Fundo**, o que excede é cortado
- Por ser um parâmetro novo, aparece no fim do painel, depois de **Proxima em**.

## [0.6.0] - 2026-12-06

Controles manuais e contagem regressiva.

### Adicionado
- Botões **Anterior** e **Proxima**: trocam a imagem na hora (com a transição normal) e o tempo
  recomeça. Vários toques seguidos somam; imagens com defeito são puladas.
- Botão **Pausar**: segura a imagem atual; apertar de novo continua de onde parou. Enquanto
  pausado, o botão se chama "Continuar (pausado)". A pausa não fica salva na composição.
- Botão **Reiniciar**: volta à primeira imagem.
- Campo **Proxima em**: quanto falta para a próxima imagem e a posição na pasta, por exemplo
  `7 s (3/8)` ou `pausado - 7 s (3/8)`.
- Todos os botões podem ser mapeados em teclado/MIDI/OSC pelo próprio Resolume.

## [0.5.0] - 2026-12-06

Pasta escolhida livremente.

### Adicionado
- Botão **Escolher pasta**: abre a janela de pastas do próprio sistema (Explorer/Finder) para
  escolher **qualquer** pasta. O Resolume continua rodando enquanto a janela está aberta.
- O parâmetro **Pasta** agora é o caminho da pasta. Dá para colar um caminho, inclusive entre
  aspas, e ele fica salvo na composição.
- O nome do parâmetro mostra quantas imagens a pasta tem: "Pasta (8 imagens)".

### Removido
- Biblioteca e diretório padrão (`Documentos/Slideshow`), o menu de subpastas e o parâmetro
  **Biblioteca**.

### Atenção
- Composições salvas com as versões de teste anteriores precisam escolher a pasta de novo.

## [0.4.1] - 2026-12-06

### Corrigido
- Com a biblioteca vazia, o menu **Pasta** mostrava só "(nenhuma)", um botão que não fazia nada
  ao clicar. Agora ele diz onde criar as subpastas: "Crie subpastas em Documents/Slideshow e
  clique em Atualizar".

## [0.4.0] - 2026-12-06

Fundo desfocado.

### Adicionado
- Parâmetro **Fundo**: o que aparece em volta de uma imagem que não ocupa o canvas inteiro.
  - `Preto` (padrão)
  - `Desfocado`: a própria imagem ampliada, desfocada e escurecida, sem barras
  - `Transparente`: mostra as layers de baixo
- **Desfoque** (0–100%, padrão 50%) e **Brilho fundo** (0–100%, padrão 60%), visíveis só com
  `Desfocado`.
- PNGs com transparência ficam sobre o fundo escolhido.

### Desempenho
- O desfoque usa uma miniatura de cada imagem, gerada em segundo plano, e só é calculado onde
  o fundo aparece. Com a arte ocupando o canvas inteiro, o custo é zero.

## [0.3.0] - 2026-12-06

Seleção de pasta por lista.

### Adicionado
- Biblioteca de slideshows: cada subpasta de **`Documentos\Slideshow`** é um slideshow. A pasta
  é criada automaticamente.
- Parâmetro **Pasta**: menu com as subpastas e o número de imagens de cada uma. `(nenhuma)`
  desliga o slideshow.
- Botão **Atualizar**: relê a lista de pastas e as imagens da pasta escolhida.
- Parâmetro **Biblioteca**: usa outra pasta como biblioteca (aceita caminho colado entre aspas).
- A pasta escolhida é guardada pelo nome: continua certa se outras pastas forem criadas. Se for
  apagada, aparece como "(nao encontrada)".

### Removido
- Parâmetro **Imagens** (seletor de arquivo), substituído por **Pasta**.

### Atenção
- Composições salvas com as versões de teste 0.1/0.2 precisam escolher a pasta de novo.

## [0.2.0] - 2026-12-06

Slideshow básico: substitui o Autopilot.

### Adicionado
- Exibe **todas as imagens da pasta** em loop, em ordem natural pelo nome (`2_` antes de `10_`).
- Parâmetro **Tempo (s)**: quanto tempo cada imagem fica no ar (1–120 s, padrão 12).
- Parâmetro **Transicao (s)**: duração do crossfade (0–5 s, padrão 1; 0 = corte seco).
- Timer próprio: o slideshow **continua rodando ao trocar de aba** no Resolume.
- Fade-in da primeira imagem; trocar de pasta faz crossfade sem flash preto.
- Arquivos corrompidos ou ilegíveis são pulados (aviso no log do Resolume).
- Arquivos ocultos (inclusive `._*` do macOS) são ignorados; nomes com acento funcionam.

### Desempenho
- Próxima imagem carregada em segundo plano; só 2 imagens ficam na memória de vídeo, não importa
  quantas existam na pasta.
- Envio à GPU dividido em blocos de 2 MB por quadro. No Mac, com imagens 6144×1536, um quadro
  típico leva ≈ 5–6 ms, com picos ocasionais de 10–17 ms. Ainda falta medir no Windows.

### Alterado
- O parâmetro **Imagens** agora seleciona a pasta inteira (qualquer imagem dela).

## [0.1.0] - 2026-12-06

Prova de conceito: valida que o plugin carrega no Resolume Arena (Windows e macOS).

### Adicionado
- Plugin **Slideshow** (FFGL Source) que aparece em *Sources* no Resolume Arena 7.x.
- Parâmetro **Imagens**: escolha um arquivo PNG, JPG, BMP ou TGA para exibi-lo.
- A imagem é ajustada à saída mantendo a proporção (fit), em qualquer resolução de composição.
- Leitura das imagens em segundo plano, sem travar o render.
- Builds para Windows x64 (sem dependências extras) e macOS universal (Apple Silicon + Intel).
- Documentação inicial: README, roadmap, guia de desenvolvimento.
