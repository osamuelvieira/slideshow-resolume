# Roadmap

## O problema

Antes do culto, uma linha (layer) do Resolume Arena exibe imagens de avisos e programações em
sequência, usando o **Autopilot** dos clipes ("Play Next Clip" / "Play Specific Clip", ~12 s).

1. O Autopilot depende do deck (aba) aberto: ao trocar de aba, o timer congela até voltar à aba
   original, o que prende o operador naquela aba.
2. Com "Play Next Clip", ao trocar para uma aba com clipes na mesma linha, um clipe indesejado
   pode ser disparado e ir para o telão.

## A solução

Um plugin **FFGL Source** chamado **Slideshow**. O slideshow inteiro é **um único clipe**: o plugin
carrega as imagens de uma pasta e controla tempo e transições internamente.

- Um clipe em execução continua tocando quando se troca de deck, e o timer está dentro do plugin.
- Não existe "próximo clipe": nada fora do plugin é disparado.
- A quantidade de imagens muda só colocando ou tirando arquivos da pasta.

Recomendação de operação: usar uma **layer dedicada** ao slideshow.

## Contexto de produção

- Resolume **Arena 7.x** em **Windows x64** (a máquina do culto; o desenvolvimento é feito num Mac).
- Composição de **6144×1536**, e a layer do slideshow está ligada a um slice do canvas inteiro.
  O plugin deve se adaptar a qualquer resolução.
- Só imagens estáticas (PNG/JPG). Vídeo está fora do escopo.
- Imagens em **pasta local**.

## Releases planejados

Cada recurso é um release (`vX.Y.Z`), com binários para Windows e macOS anexados.

| Versão | Recurso | Status |
|---|---|---|
| v0.1.0 | **Prova de conceito**: plugin aparece em Sources e exibe uma imagem escolhida | ✅ |
| v0.2.0 | **Slideshow básico**: todas as imagens da pasta (ordem por nome), duração configurável, crossfade, carregamento em segundo plano com no máximo 2 texturas na GPU | ✅ |
| v0.3.0 | **Controles manuais**: Próxima, Anterior, Pausar, Reiniciar (mapeáveis a MIDI/teclado/OSC) | ⏳ |
| v0.4.0 | **Enquadramento**: Fit, Fill, Stretch, Original (1:1) e cor de fundo | ⬜ |
| v0.5.0 | **Tipos de transição**: crossfade, corte, fade pelo preto, push horizontal, wipe | ⬜ |
| v0.6.0 | **Gestão da pasta**: recarregar (botão), recarga automática, ordem aleatória, loop on/off | ⬜ |
| v0.7.0 | **Duração por imagem** pelo nome do arquivo (`03_aviso_20s.png`) | ⬜ |
| v1.0.0 | **Pronto para produção**: teste de longa duração e medição de quadros no Windows (envio assíncrono via PBO, se necessário), guia do operador, ensaio em culto | ⬜ |

Legenda: ✅ lançado · ⏳ em andamento · ⬜ planejado

## Parâmetros previstos (versão 1.0)

Os nomes não têm acento de propósito, porque o Resolume usa o nome para salvar a composição.

| Parâmetro | Tipo | Descrição |
|---|---|---|
| Imagens | arquivo | Escolher qualquer imagem da pasta carrega a pasta inteira |
| Tempo (s) | slider 1–120 | Tempo de cada imagem (padrão 12) |
| Transicao (s) | slider 0–5 | Duração da transição (padrão 1; 0 = corte) |
| Tipo transição | opções | Crossfade, Corte, Fade preto, Push, Wipe |
| Ajuste | opções | Fit, Fill, Stretch, Original |
| Cor de fundo | cor | Barras do modo Fit |
| Ordem | opções | Nome do arquivo / Aleatória |
| Loop | on/off | Repetir ao chegar no fim |
| Pausar | on/off | Segura a imagem atual |
| Anterior / Próxima | botões | Avanço manual (reinicia o timer) |
| Reiniciar | botão | Volta à primeira imagem |
| Recarregar | botão | Relê a pasta sem interromper a imagem no ar |
| Recarga auto | on/off | Detecta mudanças na pasta |

## Fora do escopo (por enquanto)

- Vídeos dentro do slideshow.
- Pastas sincronizadas na nuvem (funciona, mas sem tratamento especial de arquivos em download).
