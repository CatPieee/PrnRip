"""Run sequentially on an idle machine; CSV hashes must match across builds."""
import csv
import contextlib
import pathlib
import subprocess
import sys

binary, destination = sys.argv[1:3]
baseline = sys.argv[3] if len(sys.argv) > 3 else None
root = pathlib.Path(destination)
root.mkdir(parents=True, exist_ok=True)
cases = []
for bits in (1, 2, 4):
    for channels in (1, 4):
        cases.append((8192, 8192, bits, channels, "raw"))
        cases.append((8192, 8192, bits, channels, "publish"))
cases += [(4096, 4096, b, 1, s) for b in (1, 2) for s in ("gray-legacy", "gray-ordered")]
cases += [(4096, 4096, 2, 4, "cmyk-raw"), (2048, 2048, 2, 4, "cmyk-tone")]
with contextlib.ExitStack() as stack:
    variants = {"optimized": binary, "baseline": baseline} if baseline else {"results": binary}
    outputs = {name: stack.enter_context((root / (name + ".csv")).open("w", newline=""))
               for name in variants}
    writers = {name: csv.writer(output) for name, output in outputs.items()}
    for writer in writers.values():
        writer.writerow(["scenario", "width", "height", "bpp", "channels", "threads",
                         "median_ms", "min_ms", "max_ms", "bytes", "fnv1a64"])
    for threads in (1, 4):
        for index, (w, h, bits, channels, scenario) in enumerate(cases):
            names = list(variants)
            if index % 2:
                names.reverse()  # 交替次序，减少持续升温/缓存状态随时间变化的偏差。
            for name in names:
                result = subprocess.check_output([variants[name], str(w), str(h), str(bits), str(channels),
                                                  "7", str(threads), scenario, str(root / "run")], text=True)
                writers[name].writerow(next(csv.reader([result.strip()])))
                outputs[name].flush()
                print(name + ": " + result.strip(), flush=True)
