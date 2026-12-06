# Slideshow para Resolume Arena

Plugin FFGL para **Resolume Arena 7.x** (Windows e macOS) que exibe em sequência as imagens de uma
pasta, **dentro de um único clipe**, com timer e transições próprios.

Ele foi feito para substituir o Autopilot nos avisos de antes do culto:

- ✅ **Continua rodando** quando o operador troca de aba (deck).
- ✅ **Nunca dispara outro clipe** por engano.
- ✅ Para mudar as imagens, basta colocar ou tirar arquivos da pasta.

> 🚧 Em desenvolvimento. Veja o [roadmap](ROADMAP.md) e o [changelog](CHANGELOG.md).

## Instalação

1. Baixe o arquivo do sistema no [último release](https://github.com/osamuelvieira/slideshow-resolume/releases/latest):
   - **Windows:** `Slideshow-windows-x64.zip`, que contém `Slideshow.dll`
   - **macOS:** `Slideshow-macos-universal.zip`, que contém `Slideshow.bundle`
2. Copie o arquivo para `Documentos\Resolume Arena\Extra Effects\`. Crie a pasta se ela não existir.
3. Reinicie o Resolume Arena.
4. O plugin aparece em **Sources → Slideshow**.

## Uso rápido

1. Coloque as imagens numa pasta qualquer, onde preferir. A ordem segue o nome do arquivo:
   `01_boas-vindas.png`, `02_agenda.jpg`… (`2_` vem antes de `10_`).
2. Arraste **Slideshow** para um slot de uma **layer dedicada**. Enquanto não há pasta escolhida,
   o clipe mostra a arte do Slideshow (fotos empilhadas e o nome), que vira a miniatura do clipe.
3. Clique em **Escolher pasta** e selecione a pasta na janela do sistema. Outra opção é colar o
   caminho da pasta no campo **Pasta**.
4. Dispare o clipe. Agora você pode trocar de aba à vontade: o slideshow continua rodando.
5. Opcional: para a miniatura mostrar uma das suas imagens, com ela no ar clique com o botão
   direito no clipe → **Thumbnail** → **Update**.

Mudou as imagens da pasta com o slideshow no ar? Clique em **Atualizar**: imagens novas,
apagadas ou substituídas entram no slideshow sem cortar a imagem que está no ar. Se a pasta
ficar vazia, a última imagem continua no telão.

| Parâmetro | O que faz |
|---|---|
| **Pasta** | Caminho da pasta de imagens (fica salvo na composição). O nome do parâmetro mostra quantas imagens ela tem: "Pasta (8 imagens)". Apague o texto para desligar o slideshow (volta a arte do Slideshow) |
| **Escolher pasta** | Abre a janela de pastas do sistema. O Resolume continua rodando enquanto ela está aberta |
| **Atualizar** | Relê as imagens da pasta sem cortar a imagem no ar (o plugin não fica vigiando a pasta: só relê quando você aperta) |
| **Tempo (s)** | Quanto tempo cada imagem fica no ar (1–120 s, padrão 12) |
| **Transicao (s)** | Duração da transição entre imagens (0–5 s, padrão 1; 0 = corte seco). Some do painel com Tipo transicao = Corte |
| **Fundo** | O que aparece em volta de uma imagem que não ocupa o canvas inteiro: `Preto`, `Desfocado` (a própria imagem ampliada e desfocada) ou `Transparente` (mostra as layers de baixo) |
| **Desfoque** | Intensidade do desfoque (só com Fundo = Desfocado) |
| **Brilho fundo** | Escurece o fundo desfocado para a arte se destacar (só com Fundo = Desfocado) |
| **Anterior** / **Proxima** | Volta ou avança uma imagem na hora (com a transição normal) e o tempo recomeça |
| **Pausar** | Segura a imagem atual. Aperte de novo (o botão passa a se chamar "Continuar (pausado)") para seguir de onde parou |
| **Reiniciar** | Volta à primeira imagem (na ordem aleatória, começa uma volta nova) |
| **Proxima em** | Só leitura: quanto falta para a próxima imagem e a posição na volta, por exemplo `7 s (3/8)`, ou `fim (8/8)` com Loop desligado |
| **Ajuste** | Como a imagem ocupa a saída: `Inteira (Fit)` (padrão: inteira, com fundo em volta), `Preencher (Fill)` (cobre tudo e corta as sobras), `Esticar (Stretch)` (cobre tudo e distorce) ou `Original (1:1)` (tamanho real em pixels, centralizada) |
| **Tipo transicao** | Como uma imagem vira a outra: `Crossfade` (padrão), `Corte` (troca seca), `Fade pelo preto` (a atual escurece e a próxima clareia), `Empurrar (Push)` (a próxima entra pela direita empurrando a atual) ou `Cortina (Wipe)` (uma borda suave atravessa da esquerda para a direita). Com **Anterior**, Push e Wipe vão no sentido contrário |
| **Ordem** | `Nome do arquivo` (padrão) ou `Aleatoria`: sorteia uma ordem nova a cada volta, sem repetir imagem dentro da volta e sem abrir a volta com a imagem que acabou de passar |
| **Loop** | Ligado (padrão): depois da última imagem, recomeça. Desligado: para na última imagem; **Reiniciar** toca de novo do começo |

Os botões podem ser mapeados no teclado, MIDI ou OSC pelo próprio Resolume (clique com o botão
direito no parâmetro).

Formatos: PNG, JPG, BMP e TGA. Imagens com outra proporção ficam centralizadas e enquadradas
conforme o parâmetro **Ajuste**; o espaço que sobra segue o parâmetro **Fundo**. PNGs com transparência ficam sobre o fundo escolhido.
Se um arquivo estiver corrompido, ele é pulado.

## Desenvolvimento

Veja [CLAUDE.md](CLAUDE.md) para instruções de build e as regras do repositório.
