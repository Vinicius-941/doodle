# Arena de RAM do jogo

O processo que executa o jogo fornece a `doodle::ram::initialize` uma região gravável de exatamente 33.554.432 bytes, alinhada a 16 bytes. A arena não obtém mais páginas por conta própria. A reserva física e a proteção dessa região em relação ao Linux dependem do emulador e da inicialização do convidado.

## Integração

Vincule `game_ram.cpp` uma vez no executável convidado. Ative `doodle::ram::Scope game` antes de carregar os dados, bytecode e objetos de uma partida. O escopo vale na thread atual. Ative-o também nas threads do jogo. Use `Scope system(false)` apenas para serviços que pertençam de fato ao sistema. A liberação segue o endereço do bloco, mesmo após sair do escopo de alocação.

A pilha reservada com `reserveStack(tamanho)` está alinhada a 4 KiB e consome a mesma área. O chamador precisa associá-la à thread pela API do sistema e liberá-la depois de encerrá-la. A reserva sozinha não muda a pilha em execução.

Os operadores globais de C++17 cobrem `new`, `new[]`, alinhamento estendido, a variante `nothrow` e as liberações correspondentes. `allocate`, `reallocate` e `release` usam diretamente a arena em qualquer escopo. O alocador divide e reúne blocos livres e busca em classes de tamanhos. Cada cabeçalho de bloco ocupa 16 bytes. O uso considera o bloco inteiro, incluindo alinhamento final e cabeçalho. Ao realocar com mudança de endereço, os dois blocos precisam caber durante a cópia. Recusar uma realocação preserva o conteúdo anterior.

Use `stats()` para obter uso, pico, número de alocações, blocos vivos, maior bloco livre para alinhamento comum, pedidos negados e motivo da última recusa. As operações diretas devolvem ponteiro nulo em falha. O `new` comum lança `std::bad_alloc`. O alocador não desvia para o heap do sistema ao esgotar o espaço de jogo.

Libere objetos e referências antes de chamar `reset()`. Enquanto houver blocos vivos, inclusive referências cíclicas, a função falha para evitar reuso indevido. Uma alternativa é executar cada partida em processo filho, destruir esse processo ao terminar e reinicializar a região na partida seguinte. Em depuração com compilação no mesmo processo, as tabelas únicas do parser são parte do compilador e precisam ser inicializadas no sistema antes do escopo de jogo.

## Cobertura

As alocações diretas da libc, chamadas de sistema, caches permanentes do runtime, dados estáticos vinculados ao executável, pilhas criadas pelo sistema e buffers externos não passam automaticamente pelos operadores C++. Dados privados de jogo nessas categorias devem ocupar uma reserva explícita na mesma região. Os blocos de controle do próprio alocador e a sincronização são custos fixos do serviço do sistema. A separação entre o processo do jogo e o firmware precisa ser validada no convidado.

## Teste local

De dentro desta pasta, usando um compilador C++17 no PATH, execute

```powershell
g++.exe -std=c++17 -O2 -Wall -Wextra -I../../doo-compiler -I../../vm-runtime game_ram.cpp game_ram_test.cpp ../../vm-runtime/vm.cpp ../../vm-runtime/stdlib.cpp ../../doo-compiler/compiler.cpp -static -o game_ram_test.exe
.\game_ram_test.exe
```

O teste usa um bloco local com sentinela após o fim. Exercita os limites em bytes, formatos de alocação, realocação, fragmentação, fusão dos blocos, limpeza e uma chamada de `array_create` pelo compilador e pela VM Doo. A quantidade pedida pelo array depende de `sizeof(Value)` na arquitetura em que o teste foi compilado. Este teste de alocador não comprova sozinho o isolamento da memória física nem o consumo do kernel.
