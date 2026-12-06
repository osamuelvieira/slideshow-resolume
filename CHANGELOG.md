# Changelog

Todas as mudanças relevantes deste projeto. Formato baseado em
[Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/), versionamento [SemVer](https://semver.org/lang/pt-BR/).

## [Não lançado]

## [0.1.0] - 2026-12-06

Prova de conceito: valida que o plugin carrega no Resolume Arena (Windows e macOS).

### Adicionado
- Plugin **Slideshow** (FFGL Source) que aparece em *Sources* no Resolume Arena 7.x.
- Parâmetro **Imagens**: escolha um arquivo PNG, JPG, BMP ou TGA para exibi-lo.
- A imagem é ajustada à saída mantendo a proporção (fit), em qualquer resolução de composição.
- Leitura das imagens em segundo plano, sem travar o render.
- Builds para Windows x64 (sem dependências extras) e macOS universal (Apple Silicon + Intel).
- Documentação inicial: README, roadmap, guia de desenvolvimento.
