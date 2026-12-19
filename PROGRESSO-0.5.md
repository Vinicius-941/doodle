# Doodle 0.5 · Entrega local

Base 0.4 em work/doodle05. Comandos de geração com o Python de v03-tools, a partir dessa cópia.

    python platform/build.py host init sdk
    python platform/package.py

Compilação e empacotamento concluídos. Os registros locais são out/release.log e out/package05.log. Nenhum teste desta rodada foi executado a pedido do usuário. Implementado aqui indica presença em código, sem aceite funcional. O empacotamento compilou doo-craft, quadrado e test-3d. O compilador escreve bytecode no catálogo, o host entrega o programa ao Linux convidado e a VM executa o jogo.

| Etapa | Estado de implementação e localização |
|---|---|
| 01 | Base e contratos registrados em platform/sdk/Doo05.md |
| 02 | Fonte .doo, modelos e migração em platform/sdk/doo.ps1 |
| 03 | Pacote .dgame e comandos de instalação em platform e doo.ps1 |
| 04 | .dsave e slots na CLI. Migração de esquemas desconhecidos pendente |
| 05 | Fluxo, escopos, interpolação e desestruturação em doo-compiler/compiler.cpp |
| 06 | Tipagem dinâmica com guardas opcionais, enum e vm-runtime/data.inc |
| 07 | Funções e closures em compiler.cpp e tasks.inc. Interfaces locais por nome e aridade |
| 08 | Parcial. Módulos fixados e cache de projeto em analysis.ps1. Falta recompilação seletiva por módulo |
| 09 | Erros, tarefas e eventos em vm-runtime/tasks.inc. Suspensão direta na tarefa |
| 10 | Coleta de ciclos e verificação de pilha em vm-runtime. Sem medição de recuperação ou estouro |
| 11 | Otimização de constantes em compiler.cpp e modo release em tools/doo_tool.cpp |
| 12 | Dados, matemática, entrada e leitura de recursos em data.inc e platform |
| 13 | Reuso de cenas, componentes e desenho de sdk/prefabs e platform. Cobertura avançada de UI pendente |
| 14 | Renderização 3D existente e métricas. Cobertura de materiais e lotes pendente |
| 15 | Streaming WAV e transição de ganho. Mistura avançada por grupos pendente |
| 16 | Parcial. Passo fixo e consultas de colisão em sdk/physics.cpp e sweep.inc. Sem solver geral de polígonos 2D |
| 17 | Parcial. Contatos, máscaras, impulsos e varredura de esfera. Raycast aproximado e sem terreno |
| 18 | CLI e execução de testes disponíveis. lint usa o compilador e fmt é limitado a espaços finais |
| 19 | Serviço local em analysis.ps1. Referências lexicais e inferência de membros heurística |
| 20 | Depurador em debugger_cli.h e perfil em platform. Sem medições nesta rodada |
| 21 | Recarga entre quadros de programas compatíveis. Não há migração de esquema nem garantia de rollback conjunto de mídia e código |
| 22 | Doo05.md, Referencia05.md e API05.md. Índice gerado por registro literal |
| 23 | ZIPs D e U gerados em outputs/Doodle-0.5. Aceite em execução não realizado |

As lacunas de implementação acima permanecem abertas independentemente da ausência de testes.