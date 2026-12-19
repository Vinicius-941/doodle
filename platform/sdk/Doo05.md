# Doodle 0.5 · Build local do SDK para Windows x64

Extraia em uma pasta gravável. Abra o terminal ao lado de doo.cmd. A fonte continua sendo **main.doo**. Jogos 0.4 não precisam trocar de extensão. O SDK usa o Windows PowerShell e o .NET Framework do Windows.

## Do projeto ao pacote

```powershell
.\doo.cmd new "Minha cena" 2d minha-cena
.\doo.cmd check "Minha cena"
.\doo.cmd run "Minha cena"
.\doo.cmd pack "Minha cena"
.\doo.cmd verify "Minha cena\.doodle\minha-cena.dgame"
.\doo.cmd install "Minha cena\.doodle\minha-cena.dgame"
```

Para compartilhar, entregue o arquivo .dgame. Na edição U, copie-o para catalog/ com o nome ID.dgame e reinicie o console. O arquivo importado ganha o sufixo .imported. Instale pela loja local. Uma pasta de catálogo já existente bloqueia a importação automática. O comando install da edição D substitui o pacote do mesmo ID. Use somente jogos de procedência conhecida.

## Linguagem e ferramentas

Acrescente ao final de main.doo e execute `doo.cmd test "Minha cena"`. O executor usa a VM no computador e serve para funções de lógica sem dispositivos. Cada função test_ roda com nova instância, sem chamar create.

```doo
function test_lista() {
    const soma = array_sum(range(1, 5))
    assert(soma == 10, $"Soma {soma}")
    assert(array_contains([1, 2, 3], 3))
    assert(circle_hits(0, 0, 5, 7, 0, 3))
    assert(rect_hits(0, 0, 10, 10, 4, 4, 2, 2))
}
```

- const impede reatribuição local. Objetos referenciados ainda podem mudar. range aceita fim ou início, fim e passo opcional. O fim é exclusivo. Máximo de 262144 elementos.
- Use comentários /* ... */, texto multilinha entre três aspas duplas e $"Valor {x + 1}" para interpolação simples sem aspas ou chaves aninhadas. bytes_length conta bytes.
- complete main.doo --line 11 --column 10 sugere nomes por prefixo, escopo lexical e ambiente do compilador. Linha e coluna começam em 1. doc NOME pesquisa símbolos e Markdown. lint executa a validação do compilador. fmt limpa espaços finais e ignora fontes com texto multilinha.
- watch PASTA abre o console e observa alterações. A VM valida o novo bytecode entre quadros e conserva as instâncias se nomes, campos, componentes e herança coincidirem. Verifique console.log. Reinicie se o esquema mudar. Recursos gráficos são recarregados e novas reproduções usam o som novo. Não há migração automática de estado. Evite editar saves durante uma partida.
- physics_rate(60) habilita passos de física de 1/60 s. O callback fixed_step() roda antes de cada passo. Use 1 / physics_rate() como intervalo nele. Até oito passos por quadro, descartando atraso adicional. physics_alpha() indica a fração restante. physics_rate(0) restaura o modo legado. O ritmo de apresentação permanece livre.
- circle_hits recebe dois grupos x,y,raio. rect_hits recebe dois grupos x,y,largura,altura positivos. raycast(origem, direção, alcance) usa vec3, ignora o próprio objeto e sensores e devolve nil ou um registro com object, distance, point e normal. Consulta aproximada para caixas, esferas e cápsulas, sem terreno.

## Transferência de progresso

Com o console fechado, depois de gravar uma partida, rode na origem e no destino, respectivamente:

```powershell
.\doo.cmd save export minha-cena progresso.dsave
.\doo.cmd save import minha-cena progresso.dsave
```

O slot default corresponde ao save ativo. Para guardar uma cópia separada, acrescente o nome de um slot ao comando import. Exporte esse slot e importe explicitamente para default quando desejar ativá-lo. O comando recusa substituir um slot ocupado sem o nome e --replace. Mantenha um backup externo.

## Formatos experimentais v1

O .dgame é um ZIP com dgame.json UTF-8, versão de runtime, entrada jogo.doobc, versão do bytecode, identidade, capa, resolução, idiomas, permissão de save e tabela de arquivos com tamanho e SHA-256. Inclui manifesto.sha256 para o instalador existente. Não executa plugins nativos. A verificação de integridade não autentica o autor. A VM valida o programa ao abrir.

O .dsave é um ZIP com dsave.json UTF-8 e payload. Os metadados incluem ID, versão do formato e do esquema, versão do jogo, slot, bytes e SHA-256. O corpo usa a serialização da 0.4. Esquemas desconhecidos são recusados. Não há conversão automática entre versões futuras.
