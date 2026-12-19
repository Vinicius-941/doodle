# Doodle Sans

Doodle Sans é a fonte bitmap autoral que o host SDL/OpenGL usa no firmware e nos jogos. Os glifos ficam no executável, então a aparência não depende de fontes instaladas no computador. A expansão horizontal e vertical usa blocos de pixels inteiros, a medição é compartilhada com os recursos de layout e não há suavização.

## Tamanhos

O argumento `size` de `draw_text(x, y, texto, size, cor[, alpha])` seleciona um atlas pixelado. Os tamanhos de referência são 10, 12, 14, 16 e 20 px. Nos tamanhos 10 e 12, a célula 5×7 cresce para cerca de 7×10 ou 7×12 pixels; nos demais, largura e altura crescem juntas por blocos sólidos. `string_width`, `string_shorten` e `string_wrap` usam exatamente os mesmos avanços de glifo.

| `size` | Altura do glifo | Uso sugerido |
|---:|---:|---|
| 10 | 10 px | notas e etiquetas curtas |
| 12 | 12 px | texto de interface e ajuda |
| 14 | 14 px | itens e títulos pequenos |
| 16 | 16 px | título de tela |
| 20 ou mais | 20 px | chamadas e marca |

O ajuste **Texto maior** nas Configurações aumenta em 2 px a altura do glifo e grava a preferência do sistema. No host SDL vale para firmware, aplicativos e jogos; a largura e a seleção de glifo permanecem iguais para preservar os layouts em 320 × 180.

## Cobertura

A tabela foi desenhada à mão e separa caixa alta de caixa baixa. Inclui letras latinas, números, acentos usados em português (á, ê, ã, ç e versões em caixa alta), pontuação, operadores básicos e indicadores ordinais `º` e `ª`. O BOM e as quebras de linha de arquivos são ignorados. Os símbolos de interface `×`, `÷`, `•` e traços tipográficos têm equivalentes bitmap compactos. Um caractere fora dessa cobertura usa um glifo de reserva.

## Manutenção

O atlas está em `simulator/doodle_sans.h`. Cada letra começa como sete linhas de cinco bits; o rasterizador faz a expansão com blocos sólidos alinhados aos pixels. Quando a tabela muda, mantenha `widthFor`, `gapFor` e a função `measure` em sincronia: elas definem a quebra de linha e o alinhamento dos controles. A fonte não é um TTF e não usa SDL_ttf.
