# Auditoria de inferência: SYNaPSe, MyeLiN e IREE

Revisão inspecionada do IREE: `70491fba035c8687cebe2d70eda0c31cc8d57bae` (submodule de MyeLiN). Esta matriz registra o estado **observado antes das correções desta auditoria**. “Implementada” significa que há um caminho ligado ao build e à execução; não implica que tenha sido medido em todos os dispositivos. Os estados WebGPU se referem a este commit pinned e ao build atual do PLeX.

| # | Capacidade | Estado | Evidência no código / dependência | Ação necessária |
|---|---|---|---|---|
| 1 | Residência adaptativa GPU/RAM/armazenamento | Parcial | `MyeLiN/src/runtime/runtime.cpp` (`parameter_mode`, `trim_parameter_cache`); `SYNaPSe/src/compiler/compiler.cpp` (`write_parameters_cache`). Somente páginas de pesos hospedadas na RAM são controladas; IREE HAL/Stream escolhe alocações de GPU. | Preservar a divisão; corrigir descarte por páginas e não alegar migração genérica de tensores. |
| 2 | Scheduling ciente de memória | Parcial | `SYNaPSe/src/compiler/compiler.cpp` aplica `stream.partitioning` com `MinPeakMemory`/`MaxConcurrency`/`Debug`; IREE `Stream/Transforms/Passes.cpp` executa agendamento. Não há planejador dinâmico de pressão em WebGPU. | Preservar Stream; medir o efeito antes de acrescentar política dinâmica. |
| 3 | Carregamento com poucas cópias | Parcial | `MyeLiN/src/runtime/package.cpp` usa `mmap`; `runtime.cpp` passa faixa da seção de parâmetros a `iree_io_file_handle_wrap_host_allocation`. Entradas host ainda usam `iree_hal_buffer_view_allocate_buffer_copy`. | Corrigir apenas cópias evitáveis demonstradas; zero copy para WebGPU não é garantido. |
| 4 | Carregamento preguiçoso de tensores | Parcial | `MyeLiN/src/runtime/runtime.cpp` cria provider IREE e inicializa variantes sob demanda; `package.cpp` mapeia `.mln` por demanda de página do SO. | Preservar; testar caminho de parâmetros não residentes. |
| 5 | Pool/reutilização de buffers | Implementada | IREE pinned `Stream/Transforms/Passes.cpp` chama reuse allocations; `MyeLiN/src/runtime/runtime.cpp` reutiliza `iree_runtime_call_t` por entrypoint. | Preservar, sem allocator paralelo. |
| 6 | Orçamento de memória | Parcial | `MyeLiN/src/runtime/memory.cpp` lê MemAvailable/cgroup v2; `runtime.cpp` faz admissão de pesos residentes e verifica estatísticas HAL. Não é um limite rígido de pico de processo/GPU. | Testar limites, documentar semântica e evitar falsa garantia. |
| 7 | Weight streaming | Parcial | Política `loading` em `SYNaPSe/src/compiler/compiler_api.cpp` e `compiler.cpp`; `MyeLiN/src/runtime/runtime.cpp` usa provider IREE e descarta páginas após uso. | Corrigir granularidade de descarte e medir contra residente em modelos densos. |
| 8 | Prefetch assíncrono | Parcial | `MyeLiN/src/runtime/runtime.cpp` (`prepare_parameters`) e `package.cpp` (`MADV_WILLNEED`); IREE pinned possui `stream.async.parameter.load`, mas o caminho atual de dicas do SO não comprova overlap de I/O e compute. Antes da correção, o bit `Prefetched` do descritor era ignorado. | Respeitar o bit do artefato, preservar override explícito de runtime e não chamar dica do SO de overlap garantido. |
| 9 | Residência por camada | Parcial | `SYNaPSe/include/syn/police.hpp`, `src/compiler/manifest.cpp` e `MyeLiN/src/runtime/configuration.cpp` resolvem políticas por caminho. | Preservar; testar escopo e herança em artefato real. |
| 10 | Pesos quantizados compactos | Implementada | `SYNaPSe/src/compiler/weights_pack.cpp`, `compiler.cpp` e índice de pesos do `.mln`; codecs são carregados como packages. | Preservar; medir tamanho e paridade por codec. |
| 11 | Precisão mista por tensor/op | Parcial | `SYNaPSe/src/compiler/manifest.cpp`, `compiler_api.cpp` e `Qwen3.5/synps.toml` aplicam schemes por caminho. | Preservar; validar variantes específicas de WebGPU. |
| 12 | Cálculo direto quantizado | Parcial | `SYNaPSe/include/syn/operations.hpp` valida compatibilidade; lowering e fusão dependem de codec/backend/IREE. Não há prova geral de matmul direto para todo codec e target. | Inspecionar Flow/Stream/HAL e comparar latência/números antes de especializar. |
| 13 | Fusão de operadores | Implementada | `SYNaPSe/src/compiler/compiler.cpp` usa pipeline padrão IREE de dispatch creation até HAL; IREE `Flow` e codegen fazem fusão. | Preservar; inspecionar IR dos workloads críticos. |
| 14 | Autotuning de kernels GPU | Ausente | Não há fluxo de benchmark e seleção automática de configurações no compilador PLeX. IREE tem tuning, mas não foi integrado como autotuner de deploy. | Não implementar sem workload/hardware e custo de busca definidos; permitir tuning por package quando medido. |
| 15 | Estado persistente | Implementada | `MyeLiN/include/mln/runtime/runtime.hpp` e `src/runtime/runtime.cpp` expõem `Session::state`; Qwen3.5 usa `decoder.storage`/`decoder.recurrent`. | Preservar. |
| 16 | KV cache paginado/limitado | Parcial | Estado genérico existe; `Qwen3.5/src/qwen3_5/model.cpp` guarda storage/recurrent. Não há paginador KV genérico no MyeLiN. | Manter estratégia no port/modelo e usar buffers/Stream do IREE; validar contexto longo. |
| 17 | Prefix caching | Ausente | Nenhum cache de prefixo compartilhado entre sessões no core; cache de tokenizer em Qwen3.5 não equivale a cache de estado. | Implementar somente com identidade, invalidação e custo justificados para um workload, sem especializar o core. |
| 18 | Prefill/decode adaptativos | Parcial | `Qwen3.5/src/qwen3_5/model.cpp` escolhe entrypoint de prefill/decode e tamanho de chunk; não é capacidade genérica automática do core. | Preservar no port; medir TTFT/tokens por segundo. |
| 19 | Checkpoint incremental de estado | Parcial | `MyeLiN/src/runtime/runtime.cpp` (`save_state`/`restore_state`) salva estado completo com checksum/identidade; não há delta incremental. | Preservar formato atual; delta só com benefício medido e versionamento. |
| 20 | Profiling de execução | Parcial | `MyeLiN/src/runtime/runtime.cpp` usa HAL profile sink IREE `.ireeprof`; SYNaPSe gera report de compilação. Não há cobertura universal por operador/transferência em cada backend. | Testar captura e disponibilidade por backend; integrar métricas ao Reflex quando for útil. |
| 21 | Paridade numérica de logits/estados | Parcial | Testes sintéticos em `SYNaPSe/src/compiler` e `MyeLiN/src/runtime/tests` verificam contratos; não há harness completo de logits Qwen3.5 versus referência. | Adicionar workload determinístico e tolerâncias por codec/target antes de afirmar paridade. |
| 22 | Políticas adaptativas de execução | Parcial | `MyeLiN/src/runtime/configuration.cpp` configura variantes, carregamento, concorrência e cache; `runtime.cpp` seleciona variantes. Não há autoexploração universal de hardware WebGPU. | Preservar as políticas explícitas; automatizar só com medições reproduzíveis e fallback. |

## Fronteiras verificadas

- O `.mln` contém parâmetros e índice; o provider IREE é construído a partir das seções do artefato em `MyeLiN/src/runtime/runtime.cpp`. O checkpoint original não é requerido na execução.
- O compilador separa o pipeline IREE em fases de criação de dispatch e HAL para propagar afinidade (`SYNaPSe/src/compiler/compiler.cpp`); essa extensão local merece teste de transferência entre dispositivos, mas não substitui o Stream.
- O IREE pinned inclui `stream.async.parameter.load/read/gather` e passes de lifetime/reuse (`compiler/src/iree/compiler/Dialect/Stream/Transforms`). A presença desses ops no IREE não prova que cada port PLeX os emita.
- WebGPU exige distinguir compilação WGSL, driver HAL e host Wasm. O IREE pinned contém `webgpu-spirv` no codegen SPIR-V e um driver HAL em `runtime/src/iree/hal/drivers/webgpu`; o build nativo atual do MyeLiN registra apenas CUDA, `local-sync` e `local-task`. O build de browser do MyeLiN ainda não foi comprovado; `Qwen3.5/synps.toml` seleciona CUDA. Não há benchmark WebGPU válido nesta auditoria inicial.

## Mudança aplicada nesta auditoria

`Package::File::discard` agora usa somente páginas completamente contidas na faixa solicitada. O código anterior arredondava a faixa para fora: um parâmetro pequeno podia descartar a página que continha outro parâmetro ou metadados IRPA. Isso introduzia page faults extras e fazia a política `cached` interferir na `resident`. Faixas menores que uma página não podem ser descartadas isoladamente pelo `madvise`; permanecem residentes até a pressão normal do SO. O teste `mln_package` cobre faixas parciais e múltiplas páginas, além de verificar o conteúdo após o descarte.

`runtime.parameter_prefetch`, quando ausente, agora respeita `Weight::Residency::Prefetched` ou `CachedPrefetched` de cada parâmetro. O valor explícito `0` desliga o prefetch; um valor positivo define quantos parâmetros não residentes serão antecipados, mesmo quando o artefato não marca prefetch. Isso corrige a diferença anterior entre a política de compilação e o comportamento real do runtime. O teste `mln_configuration` verifica a distinção entre ausência, zero e um override positivo. A antecipação ainda é `MADV_WILLNEED`, que pode ser ignorada pelo SO e não promete I/O assíncrono concluído.

## Validação efetuada

- `cmake --build build --target mln_package_test -j8`: passou.
- `ctest --test-dir build/src/runtime --output-on-failure`: 8/8 testes passaram.
- `mkdocs build --strict -d /tmp/plex-doc-audit` no repositório de documentação: passou.

## Integração posterior com a sinalização do IREE

O runtime agora envia `IREE_VM_SIGNAL_LOW_MEMORY` uma vez a variantes ociosas quando o orçamento `runtime.memory` impede a seleção de todas elas; a seleção é reavaliada antes de falhar. No IREE pinned, o módulo HAL encaminha o sinal para `iree_hal_device_trim` de todo o grupo e o módulo IO Parameters o encaminha ao provider, que libera seu cache de arquivos HAL importados. O descarte de dispositivos após hooks Wasm continua chamando `iree_hal_device_trim` diretamente: enviar `LOW_MEMORY` em todo prompt também esvaziaria o cache do provider, potencialmente prejudicando a latência. O orçamento continua uma política PLeX e as estatísticas HAL continuam sendo a fonte dos bytes alocados. O sinal não deve ser confundido com a política LRU de páginas mapeadas do `.mln`.

Após esta mudança, o build de `mln_runtime` com `-j8` e os 8 testes do runtime passaram. Os testes de compilação `syn_lowering`, `syn_compatibility` e `syn_multi_device` também passaram usando os binários de teste existentes. Ainda falta um teste de integração com uma variante carregada e pressão real de memória para comprovar o efeito do novo sinal sobre o provider e o dispositivo.

## Correspondência com mecanismos do IREE pinned

| Implementação PLeX | Mecanismo IREE disponível | Decisão |
|---|---|---|
| `scheduling.favor` | `stream.partitioning` e passes de scheduling | Preservar tradução SYNaPSe; não criar scheduler de grafo no runtime. |
| Afinidade e topologia dos targets | HAL target devices, device affinity e Stream transfer placement | Preservar o passe de afinidade local que conecta políticas por caminho aos dispatches do IREE; transferências internas são responsabilidade Stream. |
| Pool/reutilização de recursos temporários | `schedule-allocation`, `reuse-allocations`, timepoints | Preservar IREE; não implementar pool paralelo. |
| Parâmetros e archive de pesos | IO Parameters, IRPA e parameter index provider | Preservar `.mln` como fronteira pública; o provider consome a seção incorporada. |
| Prefetch por política | `stream.async.parameter.load/read/gather` e provider | O IR gerado em `SYNaPSe/build/test-loop-empty-phases/myelin.7.stream.mlir` contém `stream.cmd.parameter.load`, timepoints e `stream.cmd.copy`: o carregamento do grafo já passa pelo IREE. O prefetch adicional por `MADV_WILLNEED` é apenas dica de paginação; falta comprovar overlap em workloads reais. |
| Cache de páginas com orçamento | O provider pinned tem `iree_hal_file_cache` | Manter política PLeX: o cache IREE guarda arquivos HAL importados por dispositivo/fila, não implementa orçamento LRU de páginas dos pesos. |
| Recuperação sob pressão | `IREE_VM_SIGNAL_LOW_MEMORY` | Integrado quando o orçamento impede a seleção; sinal chega a HAL e IO Parameters. |
| Arquivo `.mln` mapeado | `iree_io_file_mapping_t` | Manter parser/mapeamento de pacote independente do IREE; usar provider IREE para a seção de pesos. Uma troca aqui forçaria IREE como dependência do package reader mínimo sem eliminar o formato `.mln`. |
| Chamadas VM reutilizadas | `iree_runtime_call_t` | Manter wrapper VM atual: `iree_runtime_session_t` pinned documenta acesso a um único dispositivo, enquanto PLeX usa grupo HAL multidevice. Reavaliar se IREE ampliar essa API. |
| Transferência entre entrypoints de aplicação | HAL device transfer APIs | Preservar HAL; Stream não pode planejar transferências fora do grafo compilado. Medir staging host entre drivers antes de otimizar. |
| Perfil de execução | HAL profile sink e `.ireeprof` | Preservar integração atual; Reflex é camada de UX. |
| Tuning | IREE tuning spec | Preservar `tuning_spec` traduzido para a opção do compilador; autotuning por benchmark permanece trabalho separado. |

O IREE pinned não fornece cache de prefixo, checkpoint incremental de estado de aplicação, orçamento rígido de processo ou política automática universal de escolha entre variantes. Essas capacidades não devem ser declaradas prontas por existir um op de grafo ou uma API HAL próxima.
- `git diff --check`: passou.

Não há nesta execução uma comparação válida de TTFT, tokens/s, paridade de logits ou pico de WebGPU: o `.mln` local de Qwen3.5 tem 1.451.569.152 bytes, seleciona CUDA em `Qwen3.5/synps.toml`, e o runtime atual liga Wasmtime nativo em `MyeLiN/src/runtime/CMakeLists.txt`. O compilador WebGPU foi configurado em SYNaPSe, mas seu build ainda não foi concluído; esse fato impede inferência e benchmark WebGPU em navegador. Esses resultados não devem ser apresentados como aprovação de produção WebGPU.
