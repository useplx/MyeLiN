# MyeLiN Runtime for Python

This package exposes the stable MyeLiN C ABI. Set `MLN_RUNTIME_LIBRARY` when
`libmln_runtime` is not installed in the platform library search path.

```python
from myelin import Metadata, Runtime

with Runtime("myelin.toml") as runtime:
    with runtime.session() as session:
        metadata = Metadata.read("application.mln")
        print(metadata.backends)
        print(metadata.requirements)
        session.load("application.mln", backend=metadata.backends[0])
        for chunk in session.stream(b"prompt"):
            print(chunk.decode(errors="replace"), end="", flush=True)
```

Package warnings are emitted through Python's `warnings` module by default.
`Session.set_diagnostic_handler()` accepts a callback returning `"continue"`,
`"ignore"`, or `"promote"` when an application needs explicit policy.

`Runtime.devices()` enumerates the drivers and physical devices reported by
the IREE HAL. `Session.devices()` reports initialized artifact devices; with
lazy variant loading, later candidates appear after the scheduler samples them.
`Metadata.backends` is the source of truth for selectors: it contains the
normalized backends actually compiled into the `.mln`. Omitting `backend` from
`Session.load` leaves selection to the runtime scheduler. `variant_loading` in
`myelin.toml` controls whether device combinations are initialized eagerly or
when the scheduler first samples them; `variants` caps the number considered.
`module_loading` controls whether embedded Native libraries and Wasm modules
are initialized during artifact load or on their first use.

```toml
[runtime]
memory = "8GiB"
parameter_cache = "2GiB"
parameter_trace = "parameters.jsonl"
parameter_prefetch = 2
parameter_mode = "resident"

[[runtime.parameter_policies]]
path = "model.layers.*.experts.*"
mode = "cached"
scheduler = "adaptive"
variant_loading = "lazy"
module_loading = "lazy"
max_concurrency = 2
variants = 8

[runtime.profile]
output = "captures/run-{capture}.ireeprof"

[backend.local]
device = "local"
ordinal = 0
threads = 8
```

When no backend table is present, the runtime discovers devices automatically
and follows the artifact's ordered alternatives. When one or more backend
tables are present, they are the enabled set; `device` and `ordinal` select the
physical IREE device for each compatible artifact target.

The runtime validates backend ownership, applies device selection, enables
IREE profiling only when requested, and constructs an isolated `local-task`
executor with the requested number of worker threads. Adaptive routing uses
per-entrypoint latency and in-flight work. `runtime.memory` is a per-variant
threshold based on IREE HAL allocator statistics, not a reservation or total
process memory cap. It requires an IREE statistics-enabled MyeLiN build.
`parameter_mode` and `parameter_policies` select residency at runtime, overriding
artifact hints without rebuilding. `*` matches one path component; rules also
match descendant parameter paths, and the most specific matching rule wins.
`parameter_cache` is required for cached ranges and
sets their LRU budget. `parameter_prefetch` sets the read-ahead depth for
nonresident ranges, and `parameter_trace` enables an access trace for policy
tuning.

`Metadata` also exposes sections, public entrypoints, typed signatures (with
input dtypes and shapes), deployment, parameters, and ABI/platform
requirements. `Buffer` supports shaped multi-buffer invocation, state, and
assets through the same C ABI used by the C++ runtime.

`Session.save_state(path)` and `Session.restore_state(path)` persist generic
named algorithm state with artifact identity and checksum validation. Replay
parameter traces with `myelin-trace parameters.jsonl --budgets 256 512 1024`.
