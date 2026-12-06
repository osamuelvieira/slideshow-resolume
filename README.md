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

1. Na pasta **`Documentos\Slideshow`**, crie uma subpasta para cada slideshow e coloque as imagens
   dentro dela. A pasta `Slideshow` é criada automaticamente na primeira vez que o plugin carrega.
   ```
   Documentos\Slideshow\
     Domingo manha\   01_boas-vindas.png  02_agenda.jpg  10_ofertas.png
     Santa Ceia\      ...
   ```
   A ordem segue o nome do arquivo (`2_` vem antes de `10_`).
2. Arraste **Slideshow** para um slot de uma **layer dedicada**.
3. No menu **Pasta**, escolha a subpasta. Ao lado do nome aparece quantas imagens ela tem.
4. Dispare o clipe. Agora você pode trocar de aba à vontade: o slideshow continua rodando.

Criou uma pasta nova ou mudou as imagens com o Resolume aberto? Clique em **Atualizar**.
Com a biblioteca vazia, o menu **Pasta** mostra onde criar as subpastas.

| Parâmetro | O que faz |
|---|---|
| **Pasta** | Qual subpasta da biblioteca exibir. `(nenhuma)` desliga o slideshow |
| **Atualizar** | Relê a lista de pastas e as imagens da pasta escolhida (recomeça da primeira) |
| **Tempo (s)** | Quanto tempo cada imagem fica no ar (1–120 s, padrão 12) |
| **Transicao (s)** | Duração do crossfade entre imagens (0–5 s, padrão 1; 0 = corte seco) |
| **Biblioteca** | Opcional: caminho de outra pasta biblioteca. Vazio = `Documentos\Slideshow` |
| **Fundo** | O que aparece em volta de uma imagem que não ocupa o canvas inteiro: `Preto`, `Desfocado` (a própria imagem ampliada e desfocada) ou `Transparente` (mostra as layers de baixo) |
| **Desfoque** | Intensidade do desfoque (só com Fundo = Desfocado) |
| **Brilho fundo** | Escurece o fundo desfocado para a arte se destacar (só com Fundo = Desfocado) |

Formatos: PNG, JPG, BMP e TGA. Imagens com outra proporção ficam centralizadas, inteiras, e o
espaço que sobra segue o parâmetro **Fundo**. PNGs com transparência ficam sobre o fundo escolhido.
Se um arquivo estiver corrompido, ele é pulado.

## Desenvolvimento

Veja [CLAUDE.md](CLAUDE.md) para instruções de build e as regras do repositório.
