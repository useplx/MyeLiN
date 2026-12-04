from __future__ import annotations

import argparse
import json
from collections import OrderedDict
from pathlib import Path
from typing import Iterable


def read_trace(path: Path) -> list[tuple[str, int]]:
    events: list[tuple[str, int]] = []
    with path.open("r", encoding="utf-8") as source:
        for line_number, line in enumerate(source, 1):
            if not line.strip():
                continue
            try:
                event = json.loads(line)
                if event.get("action") != "access":
                    continue
                name = event["parameter"]
                size = event["bytes"]
                if not isinstance(name, str) or not name:
                    raise ValueError("parameter must be a non-empty string")
                if not isinstance(size, int) or isinstance(size, bool) or size < 0:
                    raise ValueError("bytes must be a non-negative integer")
                events.append((name, size))
            except (KeyError, TypeError, ValueError, json.JSONDecodeError) as error:
                raise ValueError(f"{path}:{line_number}: invalid trace event: {error}") from error
    if not events:
        raise ValueError(f"{path}: trace contains no parameter access events")
    return events


def simulate(events: Iterable[tuple[str, int]], capacity: int) -> dict[str, int | float]:
    cache: OrderedDict[str, int] = OrderedDict()
    resident_bytes = hits = misses = loaded_bytes = 0
    for name, size in events:
        cached_size = cache.pop(name, None)
        if cached_size is not None:
            hits += 1
            resident_bytes -= cached_size
        else:
            misses += 1
            loaded_bytes += size
        if size <= capacity:
            while cache and resident_bytes + size > capacity:
                _, evicted_size = cache.popitem(last=False)
                resident_bytes -= evicted_size
            cache[name] = size
            resident_bytes += size
    count = hits + misses
    return {
        "capacity": capacity,
        "hits": hits,
        "misses": misses,
        "hit_rate": hits / count if count else 0.0,
        "loaded_bytes": loaded_bytes,
    }


def format_bytes(value: int) -> str:
    units = ("B", "KiB", "MiB", "GiB", "TiB")
    amount = float(value)
    for unit in units:
        if amount < 1024 or unit == units[-1]:
            return f"{amount:.2f} {unit}"
        amount /= 1024
    return f"{amount:.2f} TiB"


def main() -> int:
    parser = argparse.ArgumentParser(description="Replay generic MyeLiN parameter access traces")
    parser.add_argument("trace", type=Path)
    parser.add_argument(
        "--budgets",
        nargs="+",
        type=int,
        default=[256, 512, 1024, 2048, 4096],
        metavar="MIB",
        help="cache budgets to simulate in MiB",
    )
    args = parser.parse_args()
    if any(budget < 0 for budget in args.budgets):
        parser.error("cache budgets must be non-negative")
    try:
        events = read_trace(args.trace)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f"accesses: {len(events)}")
    print(f"total access bytes: {format_bytes(sum(size for _, size in events))}")
    print("budget_mib  hits     hit_rate  bytes_loaded")
    for budget in sorted(set(args.budgets)):
        result = simulate(events, budget * 1024 * 1024)
        print(f"{budget:10d}  {result['hits']:7d}  {result['hit_rate']:8.1%}  "
              f"{format_bytes(int(result['loaded_bytes']))}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
