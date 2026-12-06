# Roadmap

Atualizado a cada release. Legenda: ✅ concluído · 🔨 em andamento · ⬜ a fazer · 🧪 aguardando teste

## Resumo

| Versão | Recurso | Status |
|---|---|---|
| v0.1.0 | Prova de conceito | ✅ |
| v0.2.0 | Slideshow básico (pasta inteira, timer próprio, crossfade) | ✅ 🧪 Windows |
| v0.3.0 | Seleção de pasta por lista (biblioteca), substituída na v0.5.0 | ✅ |
| v0.4.0 | Fundo desfocado para imagens que não ocupam o canvas | ✅ |
| v0.4.1 | Correção: dica no menu Pasta com a biblioteca vazia | ✅ |
| v0.5.0 | Pasta escolhida livremente (janela de pastas do sistema), sem diretório padrão | ✅ |
| v0.6.0 | Controles manuais (Próxima, Anterior, Pausar, Reiniciar) e contagem regressiva | ✅ |
| v0.7.0 | Enquadramento (Fit, Fill, Stretch, Original) | ✅ |
| v0.8.0 | Tipos de transição | ✅ |
| v0.9.0 | Gestão da pasta (ordem aleatória, loop, Atualizar sem cortar) | ✅ |
| v0.9.1 | Recarga automática removida (plugin mais leve) | ✅ |
| v0.10.0 | Miniatura do clipe (hoje fica preta) | ⬜ |
| v0.11.0 | Duração por imagem pelo nome do arquivo | ⬜ |
| v1.0.0 | Pronto para produção | ⬜ |

---

## ✅ Concluído

### v0.1.0: Prova de conceito
- [x] Estrutura do projeto: CMake, FFGL SDK, stb_image
- [x] Build Windows x64 (sem dependências) e macOS universal
- [x] CI no GitHub Actions com release automático por tag
- [x] Plugin aparece em *Sources* e exibe uma imagem ajustada à saída (fit)

### v0.2.0: Slideshow básico
- [x] Todas as imagens da pasta em loop, em ordem natural pelo nome (`2_` antes de `10_`)
- [x] **Tempo (s)** de cada imagem (1–120, padrão 12)
- [x] **Transicao (s)**: crossfade de 0–5 s (0 = corte)
- [x] Timer próprio: continua rodando ao trocar de aba no Resolume
- [x] Carregamento em segundo plano, só 2 imagens na memória de vídeo
- [x] Envio à GPU dividido em vários quadros
- [x] Arquivos corrompidos são pulados; arquivos ocultos (`._*`) são ignorados; nomes com acento funcionam
- [x] Testes: unitários + host de render headless (macOS)
- [ ] 🧪 **Testar no Windows da igreja**: carregamento, cores/orientação, acentos, engasgos nas trocas

### v0.3.0: Seleção de pasta por lista
A API de plugins do Resolume só tem seletor de arquivo, não de pasta. Em vez dele, o plugin lista
as subpastas de uma pasta **biblioteca**.
- [x] Biblioteca padrão `Documentos/Slideshow`, criada automaticamente
- [x] Parâmetro **Pasta**: menu com as subpastas e o número de imagens de cada uma
- [x] Botão **Atualizar**: relê a lista de pastas e as imagens da pasta escolhida
- [x] Parâmetro **Biblioteca**: caminho de outra pasta biblioteca (opcional)
- [x] A seleção é guardada pelo nome da pasta, então continua certa se outras pastas forem criadas
- [x] O seletor de imagem antigo ("Imagens") foi removido
- Substituída pela v0.5.0: o usuário preferiu escolher qualquer pasta, sem diretório padrão.

### v0.4.0: Fundo desfocado
Quando a imagem não ocupa 100% do canvas, o espaço que sobra pode ser preenchido por uma versão
ampliada e desfocada da própria imagem, em vez de barras pretas.
- [x] Parâmetro **Fundo**: `Preto` · `Desfocado` · `Transparente`
- [x] **Desfoque**: intensidade do desfoque (só aparece com `Desfocado`)
- [x] **Brilho fundo**: escurece o fundo para a arte se destacar (só aparece com `Desfocado`)
- [x] Em qualquer resolução, e com custo baixo de GPU
- [x] Desfoque/Brilho fundo escondidos com Fundo = Preto (visto no Resolume 7.28.1, Mac)
- [ ] 🧪 Confirmar que aparecem ao escolher Desfocado

### v0.4.1: Correção
- [x] Com a biblioteca vazia, o menu Pasta mostrava um botão que não fazia nada. Agora explica o que fazer.

### v0.5.0: Pasta escolhida livremente
A API de plugins do Resolume só tem seletor de arquivo. O plugin abre a janela de pastas do
próprio sistema.
- [x] **Pasta**: caminho da pasta (pode colar; salvo na composição)
- [x] **Escolher pasta**: janela de pastas do sistema, sem travar o Resolume
- [x] **Atualizar**: relê as imagens
- [x] Contagem de imagens no nome do parâmetro: "Pasta (8 imagens)"
- [x] Sem biblioteca nem diretório padrão
- [x] Testado no Resolume Arena 7.28.1 (Mac): janela de pastas, caminho no campo e contagem de imagens
- [ ] 🧪 Testar a janela de pastas no Windows da igreja

### v0.6.0: Controles manuais e contagem regressiva
- [x] Botões **Proxima** e **Anterior** (reiniciam o timer; toques seguidos somam)
- [x] **Pausar**: segura a imagem atual (botão que alterna; não fica salvo pausado)
- [x] **Reiniciar**: volta à primeira imagem
- [x] **Proxima em**: contagem regressiva no painel, com a posição: `7 s (3/8)`
- [x] Tudo mapeável em teclado/MIDI/OSC pelo próprio Resolume
- [x] Testado no `render_test` (botões roteirizados, 6144×1536)
- [x] Testado no Resolume (Mac): botões, nome "Continuar (pausado)" e o campo Proxima em atualizando

### v0.7.0: Enquadramento
- [x] Parâmetro **Ajuste**: `Inteira (Fit)`, `Preencher (Fill)`, `Esticar (Stretch)`, `Original (1:1)`
- [x] Original sem borrar: alinhado ao pixel mesmo com saída de tamanho ímpar
- [x] Testado no `render_test` (os 4 modos; 6144×1536 com fundo desfocado)
- [x] Testado no Resolume (Mac): menu Ajuste e os quatro modos

### v0.8.0: Tipos de transição
- [x] Parâmetro **Tipo transicao**: `Crossfade`, `Corte`, `Fade pelo preto`, `Empurrar (Push)`, `Cortina (Wipe)`
- [x] Push e Wipe no sentido contrário ao apertar **Anterior**
- [x] Com `Corte`, o parâmetro Transicao (s) fica escondido
- [x] Testado no `render_test` (os 5 tipos, Anterior com Push; 6144×1536 com fundo desfocado)
- [x] Testado no Resolume (Mac): menu, os cinco tipos e Transicao (s) sumindo com Corte

### v0.9.0: Gestão da pasta
- [x] ~~Recarga automática~~ (removida na v0.9.1: o plugin só relê a pasta no **Atualizar**)
- [x] **Atualizar** relê sem recomeçar e sem cortar a imagem no ar, nem se o arquivo dela for
      apagado; pasta vazia mantém a última
- [x] Parâmetro **Ordem**: `Nome do arquivo` / `Aleatoria` (novo sorteio a cada volta, sem repetir
      a imagem que acabou de passar)
- [x] Parâmetro **Loop**: desligado, para na última imagem (`fim (n/n)`)
- [x] Testado no `render_test` (Atualizar depois de criar/apagar arquivos com o show rodando;
      6144×1536) e em testes unitários (playlist)
- [x] Testado no Resolume (Mac, v0.9.1): Ordem, Loop e Atualizar depois de copiar/apagar imagens com o clipe no ar

### v0.9.1: Recarga automática removida
- [x] Sem thread vigiando a pasta: ela só é lida ao escolhê-la e no **Atualizar**

---

## 🔨 Em andamento

Nada no momento. Próximo: v0.10.0.

---

## ⬜ A fazer

### v0.10.0: Miniatura do clipe
Hoje o clipe do Slideshow aparece preto na grade do Resolume, o que dificulta achá-lo (e saber qual
pasta ele exibe) entre os outros clipes. O Resolume tem, no clique direito do clipe, o menu
*Thumbnail* (atualizar a partir do quadro atual ou carregar de um arquivo).
- [ ] Investigar como o Resolume gera a miniatura de um source FFGL (ao criar o clipe, no
      *Thumbnail → Update*, ao abrir a composição) e por que sai preta: provavelmente ela é tirada
      de uma instância nova, antes de a primeira imagem terminar de carregar em segundo plano
- [ ] A miniatura mostra a imagem da pasta em vez de preto, inclusive no *Thumbnail → Update*
      com o clipe no ar
- [ ] Sem pasta escolhida: miniatura que identifique o plugin, sem aparecer na saída ao vivo
      (a decidir depois da investigação)
- [ ] Sem custo na saída ao vivo: nada de travar a thread de render nem de mudar o que vai ao telão
- [ ] Testar no Resolume (Mac) e no Windows da igreja

### v0.11.0: Duração por imagem
- [ ] Sufixo no nome do arquivo define o tempo daquela imagem: `03_aviso_20s.png` = 20 s

### v1.0.0: Pronto para produção
- [ ] Teste de longa duração (horas) no Windows
- [ ] Medir o custo por quadro no Windows; envio assíncrono via PBO, se necessário
- [ ] Guia do operador (1 página): preparar as pastas e operar
- [ ] Ensaio num culto real antes de substituir o Autopilot

---

## Contexto

### O problema
Antes do culto, uma layer do Resolume Arena exibe avisos e programações em sequência usando o
**Autopilot** dos clipes ("Play Next Clip" / "Play Specific Clip", ~12 s).
1. O Autopilot depende do deck (aba) aberto: ao trocar de aba, o timer congela, o que prende o
   operador naquela aba.
2. Com "Play Next Clip", ao trocar para uma aba com clipes na mesma linha, um clipe indesejado
   pode ir para o telão.

### A solução
Um plugin **FFGL Source**: o slideshow inteiro é **um único clipe**, com timer e transições
internos. Um clipe em execução continua tocando quando se troca de deck, e nada fora do plugin é
disparado. Recomendação: usar uma **layer dedicada** ao slideshow.

### Ambiente de produção
- Resolume **Arena 7.x** em **Windows x64**. O desenvolvimento é feito num Mac.
- Composição de **6144×1536**, com a layer ligada a um slice do canvas inteiro. O plugin deve se
  adaptar a qualquer resolução.
- Só imagens estáticas, em pasta local.

### Fora do escopo (por enquanto)
- Vídeos dentro do slideshow.
- Tratamento especial para pastas sincronizadas na nuvem.
