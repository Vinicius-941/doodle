# Doo 0.4 · Laços e movimento

## Experimente no console

No PowerShell, abra a pasta da edição D. Os comandos criam um projeto novo a partir do modelo 2D e usam o [exemplo de laços](exemplos/Lacos.doo) como código principal.

```powershell
.\doo.cmd new ".\Lacos" 2d lacos
Copy-Item .\sdk\exemplos\Lacos.doo .\Lacos\main.doo
.\doo.cmd check ".\Lacos"
.\doo.cmd run ".\Lacos"
```

Confira os resultados esperados. O painel mostra 16 no total e 11 ao pular o 5. Os números aparecem em ordem 8, 5, 3 e o destaque começa no 3. A muda o destaque para o 8. A barra acelera e desacelera ao longo de dois segundos de jogo. B fecha o exemplo.

## Percorra um array

```doo
var moedas = [2, 4, 10]
for (i, valor in moedas) {
    moedas[i] = valor * 2
}
var total = 0
for (valor in moedas) {
    if (valor < 6) { continue }
    total += valor
    if (total >= 20) { break }
}
```

O índice começa em zero. Índice e valor são variáveis locais do laço. Para atualizar um número no array, escreva em `moedas[i]`. O compilador avalia a expressão do array uma vez e guarda a referência, sem duplicar seus elementos. A quantidade inicial limita o número de iterações. A cada volta, o laço confere se o índice ainda existe. Remover um item durante o percurso desloca os seguintes e pode pular um elemento. Prefira retirar itens depois do laço.

O formato anterior de `for`, `while`, `break` e `continue` continua disponível. Os dois novos laços usam instruções existentes da VM. Funções novas precisam do runtime 0.4.

## Cinco funções novas

| Chamada | Resultado |
| --- | --- |
| `array_sum([2, 3, 5])` | Retorna 10. Um array vazio soma zero. Se houver valor não numérico, o erro informa o índice. |
| `array_reverse(moedas)` | Inverte a ordem no próprio array e retorna nil. Quem compartilhar o array verá a mudança. |
| `approach(x, alvo, 90 * delta_time)` | Aproxima x do alvo até o passo informado, sem passar dele. O passo deve ser não negativo. |
| `smoothstep(0, 10, 5)` | Retorna 0,5. Interpola suavemente entre 0 e 1, com extremos fixos fora do intervalo. |
| `wrap(-1, 0, 4)` | Retorna 3. O início é inclusivo e o fim é exclusivo. Serve para menus circulares e ângulos. |

Em `smoothstep` e `wrap`, o fim deve superar o início. O compilador verifica a quantidade de argumentos das cinco funções. Para conferir uma mensagem de erro, tente `wrap(1, 2)` em uma cópia do exemplo e execute `check`.
